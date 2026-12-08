"""Classroom 02「コーディング基礎」の項目を数える（project/engine・project/game）。

  python tools/review/audit_coding.py            … 項目ごとの数
  python tools/review/audit_coding.py magic -v   … マジックナンバーの残りを 1 行ずつ出す

数える物
  02_04  64bit 以下の型（int・float・Vector2 など）を const 参照で受けている引数（値で受ける）
         64bit を超える型（Vector3・std::string・std::vector など）を値で受けている引数（std::move で受け取る物は可）
  02_05  new / delete・shared_ptr
  02_06  式の中にそのまま書いた数（マジックナンバー）。対象はゲームの処理（エディタ・デバッグ用の画面と ImGui の行は除く）
         0・1・2・-1・0.5・1.0・2.0 は数えない。名前の付いた変数・項目の初期値（float speed_ = 3.0f; など）と定数の定義も数えない
  02_07  ヘッダの using namespace
  02_08  定数（constexpr・static const）の名前が kPascalCase になっていない物
"""
import collections
import os
import re
import sys

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'project'))
# エディタ・デバッグ用の物（ImGui の画面の配置の数は、名前を付けても読みやすくならないので数えない）
EDITOR = re.compile(r'(^game/editor/|Editor|FileEditor|PerformanceMonitor|RailTransferDebugger|MinimapPanel|ScreenCapture|ImGuiManager|Inspector|Panel)')
TRIVIAL = {'0', '1', '2', '-1', '0.0', '1.0', '0.5', '2.0', '-1.0', '0.0f', '1.0f', '0.5f', '2.0f', '-1.0f', '0f', '1f', '0u', '1u', '0.f', '1.f'}
NUM = re.compile(r'(?<![\w.])(\d+\.\d*f?|\.\d+f?|\d+(?:u|U|ull|ULL|f)?)(?![\w.])')
SMALL = r'(?:int|float|double|bool|char|size_t|uint8_t|uint16_t|uint32_t|uint64_t|int32_t|int64_t|unsigned(?:\s+int)?|long|Vector2|ImVec2|D3D12_GPU_DESCRIPTOR_HANDLE|D3D12_CPU_DESCRIPTOR_HANDLE|UINT|DWORD)'
BIG = r'(?:Vector3|Vector4|Matrix4x4|Quaternion|Transform|EulerTransform|std::string|std::wstring|std::vector<[^>]*>|std::array<[^>]*>|std::map<[^>]*>|std::function<[^)]*\)>)'


def read(path):
    raw = open(path, 'rb').read()
    for enc in ('utf-8-sig', 'cp932'):
        try:
            return raw.decode(enc)
        except UnicodeDecodeError:
            pass
    return raw.decode('utf-8', 'replace')


def strip(text):
    """コメントと文字列の中身を消す（行の数は保つ）"""
    text = re.sub(r'/\*.*?\*/', lambda m: '\n' * m.group(0).count('\n'), text, flags=re.S)
    text = re.sub(r'"(?:\\.|[^"\\\n])*"', '""', text)
    return re.sub(r'//[^\n]*', '', text)


def sources():
    out = {}
    for top in ('engine', 'game'):
        for base, _, names in os.walk(os.path.join(ROOT, top)):
            if 'externals' in base:
                continue
            for name in names:
                if name.endswith(('.h', '.cpp')):
                    path = os.path.join(base, name)
                    out[os.path.relpath(path, ROOT).replace(os.sep, '/')] = strip(read(path))
    return out


def is_definition(line):
    return (re.search(r'\b(constexpr|static\s+const|const\s+\w+\s+k[A-Z])\b', line)
            or re.search(r'\bk[A-Z]\w*\s*(=|\{)', line)
            or re.search(r'\benum\b|^\w+\s*=\s*\d+\s*,?$', line))


def is_named_initializer(line, path):
    """名前の付いた変数・項目の初期値（ヘッダのメンバの既定値など）"""
    return path.endswith('.h') and re.match(r'^[\w:<>,\s\*&]*\b\w+_?\s*(=|\{)[^=]', line) and not re.search(r'\breturn\b|\(', line.split('=')[0])


def magic_numbers(texts):
    hits = []
    for path, text in texts.items():
        if EDITOR.search(path):
            continue
        for number, line in enumerate(text.split('\n'), 1):
            s = line.strip()
            if not s or s.startswith('#') or is_definition(s) or is_named_initializer(s, path):
                continue
            if re.search(r'ImGui::|ImVec[24]|IM_COL32|ImColor|ImDrawList|ImU32', s):
                continue
            values = [m.group(1) for m in NUM.finditer(s) if m.group(1) not in TRIVIAL]
            if values:
                hits.append((path, number, values, s))
    return hits


def main():
    texts = sources()
    mode = sys.argv[1] if len(sys.argv) > 1 else 'all'
    verbose = '-v' in sys.argv

    small_ref, big_value, shared, using_ns, const_names = [], [], [], [], []
    for path, text in texts.items():
        for number, line in enumerate(text.split('\n'), 1):
            for m in re.finditer(r'[(,]\s*(?:\[\[\w+\]\]\s*)?const\s+(?:KazumimiEngine::)?' + SMALL + r'\s*&\s*\w*', line):
                small_ref.append((path, number, m.group(0).strip('(, ')))
            if not re.search(r'^\s*(return|auto|const\s+auto)\b', line):
                for m in re.finditer(r'[(,]\s*(?:KazumimiEngine::)?' + BIG + r'\s+(\w+)\s*(?=[,)=])', line):
                    name = m.group(1)
                    pair = texts.get(path[:-2] + '.cpp' if path.endswith('.h') else path, '')
                    if not re.search(r'std::move\(\s*' + re.escape(name) + r'\s*\)', text + pair):
                        big_value.append((path, number, m.group(0).strip('(, ')))
            if 'shared_ptr' in line:
                shared.append((path, number, line.strip()))
            m = re.search(r'\b(?:static\s+)?(?:constexpr|const)\s+(?:static\s+)?[\w:<>]+\s+(\w+)\s*(?:=|\{|\[)', line)
            # 中身の無い状態・種類のオブジェクト（static const Idle idle {}; など）は定数ではなくオブジェクトなので数えない
            if m and re.search(r'^\s*(?:static\s+|inline\s+)*constexpr|^\s*static\s+const', line) and not re.search(r'\w+\s*\{\s*\}\s*;', line):
                if not re.match(r'^k[A-Z]', m.group(1)):
                    const_names.append((path, number, m.group(1)))
        if path.endswith('.h') and re.search(r'using\s+namespace', text):
            using_ns.append((path, 0, 'using namespace'))
    new_delete = [(p, n, l.strip()) for p, t in texts.items() for n, l in enumerate(t.split('\n'), 1)
                  if re.search(r'(?<![\w:])new\s+\w|(?<![\w:])delete(\s*\[\s*\])?\s+\w', l)]
    magic = magic_numbers(texts)

    rows = [
        ('02_04 64bit 以下を const 参照で受ける引数', small_ref),
        ('02_04 64bit 超を値で受け、move していない引数', big_value),
        ('02_05 new / delete', new_delete),
        ('02_05 shared_ptr（理由のコメントがある物も数える）', shared),
        ('02_06 マジックナンバー（ゲームの処理）', magic),
        ('02_07 ヘッダの using namespace', using_ns),
        ('02_08 kPascalCase でない定数', const_names),
    ]
    for title, items in rows:
        if mode not in ('all', title.split()[0], 'magic' if '06' in title else ''):
            continue
        print(f'{title}: {len(items)}')
        if verbose or (items and len(items) <= 10 and '06' not in title):
            for item in items:
                print('   ', item[0], item[1], item[2] if '06' not in title else f'{item[2]} | {item[3][:110]}')
    if mode == 'all':
        per_file = collections.Counter(p for p, *_ in magic)
        if per_file:
            print('  マジックナンバーが多いファイル:', ', '.join(f'{p} {c}' for p, c in per_file.most_common(8)))


if __name__ == '__main__':
    main()
