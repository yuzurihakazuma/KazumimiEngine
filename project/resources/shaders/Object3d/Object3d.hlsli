typedef float4 float32_t4;
typedef float3 float32_t3;
typedef float2 float32_t2;
typedef float4x4 float32_t4x4;


struct VertexShaderOutput
{
    float4 position : SV_POSITION;
    float2 texcoord : TEXCOORD0;
    float3 normal : NORMAL0;
    float3 worldPosition : POSITION0;
    float seeThrough : TEXCOORD1; // see-through amount (0 = opaque, 1 = hidden). Dithered out in the PS. Only instanced draws set it
};

struct Material
{
    float4 color;
    int32_t enableLighting;
    float matte; // 1でハイライト（鏡面反射）を出さない。紙・フェルトなど、つやの無い素材用（C++の matte）
    float4x4 uvTransform;
    float shininess;
    float2 padding2; // C++の padding2[2]
    float emissive; // ここで112?115バイト目
    float environmentCoefficient;
};

struct DirectionalLight
{
    float4 color;
    float3 direction;
    float intensity;
};

struct DirectionalLightData
{
    DirectionalLight lights[4]; // kMaxDirectionalLights = 4
    int activeCount;
    float3 padding; // 16バイトアライメント用の空き箱
};

struct PointLight
{
    float4 color;
    float3 position;
    float intensity;
    float radius;
    float decay;
};

struct SpotLight
{
    float4 color;
    float3 position;
    float intensity;
    float3 direction;
    float distance;
    float decay;
    float cosAngle;
    float cosFalloffStart;
};

struct Camera
{
    float3 worldPosition;
};

struct DissolveData
{
    float threshold; 
};