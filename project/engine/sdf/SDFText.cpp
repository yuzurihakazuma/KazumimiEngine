#include "SDFText.h"

#include <algorithm>
#include <cstring>
#include "engine/base/DirectXCommon.h"
#include "engine/graphics/SrvManager.h"
#include "engine/graphics/ResourceFactory.h"
#include "engine/3d/obj/Obj3dCommon.h"
#include "engine/camera/Camera.h"
#include "engine/math/Matrix4x4.h"

namespace KazumimiEngine {
namespace {
constexpr int kUtf8ShiftCont1 = 6; // UTF-8：続きバイト 1 つ分のビット数(シフト量)
constexpr int kUtf8ShiftCont2 = 12; // UTF-8：続きバイト 2 つ分のビット数(シフト量)
constexpr int kUtf8ShiftCont3 = 18; // UTF-8：続きバイト 3 つ分のビット数(シフト量)
constexpr size_t kUtf8Length3 = 3; // UTF-8：3 バイト文字の長さ(バイト)
constexpr size_t kUtf8Length4 = 4; // UTF-8：4 バイト文字の長さ(バイト)
constexpr size_t kUtf8LastByte4 = 3; // UTF-8：4 バイト文字の最後のバイトの位置(先頭から)
constexpr float kDefaultBaseSize = 48.0f; // アトラスに基準サイズが無い時のフォントの基準サイズ(px)
constexpr size_t kQuadVertexCount = 4; // 1 文字の板の頂点数
constexpr size_t kQuadIndexCount = 6; // 1 文字の板のインデックス数(三角形 2 つ)
constexpr float kFallbackWorldScale = 0.01f; // 文字の大きさが 0 の時の 3D の縮小率(m/px)
constexpr int kMatrixElementCount = 16; // 4x4 行列の要素数
} // namespace


void SDFText::Initialize() {
    transformData_ = static_cast<TransformCB*>( CreateSDFMappedBuffer(transformBuffer_, sizeof(TransformCB)) );
    paramsData_ = static_cast<ParamsCB*>( CreateSDFMappedBuffer(paramsBuffer_, sizeof(ParamsCB)) );
    dirty_ = true;
}

void SDFText::SetText(const std::string& utf8Text) {
    if ( text_ != utf8Text ) { text_ = utf8Text; dirty_ = true; }
}
void SDFText::SetPosition(float x, float y) {
    if ( posX_ != x || posY_ != y ) { posX_ = x; posY_ = y; dirty_ = true; }
}
void SDFText::SetFontSize(float size) {
    if ( fontSize_ != size ) { fontSize_ = size; dirty_ = true; }
}

void SDFText::SetTransform3D(const Vector3& worldPos, float worldScale) {
    use3D_ = true;
    worldPos3D_ = worldPos;
    worldScale3D_ = worldScale;
    // ジオメトリはピクセル空間のまま共用し、3D化は行列側で行う（再構築不要）
}

void SDFText::SetScreenMode() {
    use3D_ = false;
}

std::vector<uint32_t> SDFText::DecodeUTF8(const std::string& str) {
    std::vector<uint32_t> codepoints;
    size_t i = 0;
    while ( i < str.size() ) {
        unsigned char c = static_cast<unsigned char>( str[i] );
        uint32_t cp = 0;
        if ( c < 0x80 ) {
            cp = c; ++i;
        } else if ( ( c & 0xE0 ) == 0xC0 && i + 1 < str.size() ) {
            cp = ( ( c & 0x1F ) << kUtf8ShiftCont1 ) | ( static_cast<unsigned char>( str[i + 1] ) & 0x3F );
            i += 2;
        } else if ( ( c & 0xF0 ) == 0xE0 && i + 2 < str.size() ) {
            cp = ( ( c & 0x0F ) << kUtf8ShiftCont2 )
                | ( ( static_cast<unsigned char>( str[i + 1] ) & 0x3F ) << kUtf8ShiftCont1 )
                | ( static_cast<unsigned char>( str[i + 2] ) & 0x3F );
            i += kUtf8Length3;
        } else if ( ( c & 0xF8 ) == 0xF0 && i + kUtf8LastByte4 < str.size() ) {
            cp = ( ( c & 0x07 ) << kUtf8ShiftCont3 )
                | ( ( static_cast<unsigned char>( str[i + 1] ) & 0x3F ) << kUtf8ShiftCont2 )
                | ( ( static_cast<unsigned char>( str[i + 2] ) & 0x3F ) << kUtf8ShiftCont1 )
                | ( static_cast<unsigned char>( str[i + 3] ) & 0x3F );
            i += kUtf8Length4;
        } else { ++i; continue; }
        codepoints.push_back(cp);
    }
    return codepoints;
}

// 文字列から頂点/インデックスバッファを作り直す
void SDFText::RebuildGeometry(const SDFAtlas& atlas) {
    mesh_.Clear();
    if ( text_.empty() || !atlas.IsFont() ) return;

    auto codepoints = DecodeUTF8(text_);

    // フォント生成時の基準サイズに対するスケール比
    float baseSize = atlas.GetBaseSize() > 0.0f ? atlas.GetBaseSize() : kDefaultBaseSize;
    float scale = fontSize_ / baseSize;
    float lineGap = fontSize_;

    std::vector<Vertex>   vertices;
    std::vector<uint32_t> indices;
    vertices.reserve(codepoints.size() * kQuadVertexCount);
    indices.reserve(codepoints.size() * kQuadIndexCount);

    float cursorX = posX_; // 現在のペン位置 X
    float lineTop = posY_; // 現在の行の上端 Y

    for ( uint32_t cp : codepoints ) {
        if ( cp == '\n' ) {
            cursorX = posX_;
            lineTop += lineGap;
            continue;
        }
        const SDFGlyph* g = atlas.GetGlyph(cp);
        if ( !g ) { cursorX += fontSize_ * 0.5f; continue; } // 未登録文字はスペース扱い
        if ( g->width <= 0.0f || g->height <= 0.0f ) {
            cursorX += g->advance * scale; // スペース等は送りのみ
            continue;
        }

        // 上から下モデル: 行上端 + offsetY がグリフの上端
        float x0 = cursorX + g->offsetX * scale;
        float y0 = lineTop + g->offsetY * scale;
        float x1 = x0 + g->width * scale;
        float y1 = y0 + g->height * scale;

        uint32_t base = static_cast<uint32_t>( vertices.size() );
        vertices.push_back({ x0, y0, g->u0, g->v0 });
        vertices.push_back({ x1, y0, g->u1, g->v0 });
        vertices.push_back({ x0, y1, g->u0, g->v1 });
        vertices.push_back({ x1, y1, g->u1, g->v1 });

        indices.push_back(base + 0);
        indices.push_back(base + 1);
        indices.push_back(base + 2);
        indices.push_back(base + 1);
        indices.push_back(base + 3);
        indices.push_back(base + 2);

        cursorX += g->advance * scale;
    }

    if ( vertices.empty() ) return;

    // 文字列全体のバウンズを計測（3D配置の中央揃えに使う）
    boundsMinX_ = boundsMinY_ = 1e9f;
    boundsMaxX_ = boundsMaxY_ = -1e9f;
    for ( const Vertex& v : vertices ) {
        boundsMinX_ = ( std::min )( boundsMinX_, v.x );
        boundsMinY_ = ( std::min )( boundsMinY_, v.y );
        boundsMaxX_ = ( std::max )( boundsMaxX_, v.x );
        boundsMaxY_ = ( std::max )( boundsMaxY_, v.y );
    }

    mesh_.Upload(vertices.data(), vertices.size(), indices.data(), indices.size());
}

// 変換行列（2D=正射影 / 3D=WVP）とパラメータを CB へ転送
void SDFText::UpdateBuffers() {
    if ( transformData_ ) {
        const Camera* camera = Obj3dCommon::GetInstance()->GetDefaultCamera();
        if ( use3D_ && camera ) {
            // 3D: ピクセル座標の文字列を「1行の高さ = worldScale3D_ (m)」に縮小し、
            //     バウンズ中心が worldPos3D_ に来るよう平行移動してから、カメラのVPへ。
            //     Yはスクリーン下向き→ワールド上向きなのでスケールの -k で反転する。
            float k = ( fontSize_ > 0.0f ) ? ( worldScale3D_ / fontSize_ ) : kFallbackWorldScale;
            float cx = ( boundsMinX_ + boundsMaxX_ ) * 0.5f;
            float cy = ( boundsMinY_ + boundsMaxY_ ) * 0.5f;
            Matrix4x4 world = MatrixMath::Multiply(
                MatrixMath::MakeScale({ k, -k, 1.0f }),
                MatrixMath::MakeTranslate({ worldPos3D_.x - cx * k, worldPos3D_.y + cy * k, worldPos3D_.z }));
            Matrix4x4 wvp = MatrixMath::Multiply(world, camera->GetViewProjectionMatrix());
            std::memcpy(transformData_->mat, &wvp, sizeof(float) * kMatrixElementCount);
        } else {
            // 2D: スクリーン座標の正射影
            WriteSDFScreenOrtho(transformData_);
        }
    }
    if ( paramsData_ ) {
        paramsData_->textColor[0] = color_.x;
        paramsData_->textColor[1] = color_.y;
        paramsData_->textColor[2] = color_.z;
        paramsData_->textColor[3] = color_.w * drawAlpha_;         // 近接フェードを掛ける
        paramsData_->outlineColor[0] = outlineColor_.x;
        paramsData_->outlineColor[1] = outlineColor_.y;
        paramsData_->outlineColor[2] = outlineColor_.z;
        paramsData_->outlineColor[3] = outlineColor_.w * drawAlpha_;
        paramsData_->edgeWidth = edgeWidth_;
        paramsData_->outlineWidth = outlineWidth_;
        paramsData_->boldOffset = thickness_;
    }
}

void SDFText::Update(const SDFAtlas& atlas) {
    if ( dirty_ ) {
        RebuildGeometry(atlas);
        dirty_ = false;
    }
    UpdateBuffers();
}

void SDFText::Draw(ID3D12GraphicsCommandList* commandList, const SDFAtlas& atlas) {
    if ( mesh_.GetIndexCount() == 0 ) return;

    mesh_.Draw(commandList, transformBuffer_->GetGPUVirtualAddress(), paramsBuffer_->GetGPUVirtualAddress(), atlas.GetSrvIndex());
}

} // namespace KazumimiEngine
