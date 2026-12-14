#!/bin/bash
set -e
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
SRC_ROOT=/var/tmp/lh_src
OUT="${1:-/var/tmp/lh_test3}"
ARCH_BITS="${2:-64}"

mkdir -p "$SRC_ROOT" "$OUT"
rm -f "$OUT/cpp_stubs.o"

if [ ! -f "$SRC_ROOT/.patched_v4" ]; then
  if [ ! -d "$SRC_ROOT/litehtml" ]; then
    cp -a "$ROOT/port/litehtml" "$SRC_ROOT/litehtml"
    cp -a "$ROOT/port/browser"  "$SRC_ROOT/browser"
  else
    cp -f "$ROOT/port/litehtml/src/encodings.cpp"   "$SRC_ROOT/litehtml/src/encodings.cpp"
    cp -f "$ROOT/port/litehtml/src/render_grid.cpp" "$SRC_ROOT/litehtml/src/render_grid.cpp"
    cp -f "$ROOT/port/litehtml/src/css_length.cpp"  "$SRC_ROOT/litehtml/src/css_length.cpp"
    cp -f "$ROOT/port/litehtml/src/url.cpp"         "$SRC_ROOT/litehtml/src/url.cpp"
  fi
  rm -f "$OUT/css_length.o" "$OUT/url.o" "$OUT/nova_litehtml_rt.o"

  python3 - "$SRC_ROOT/litehtml" << 'PYEOF'
import sys, pathlib, re
lh = pathlib.Path(sys.argv[1])

# 1. encodings.cpp: no-exceptions prescan
enc_p = lh / "src" / "encodings.cpp"
enc = enc_p.read_text()
m = re.search(r"    struct abort_prescan_exception.*?    // https://html\.spec\.whatwg\.org/multipage/parsing\.html#encoding-sniffing-algorithm", enc, re.S)
if m:
    repl = """    encoding prescan_for_encoding(const std::string&)
    {
        return encoding::utf_8;
    }

    // https://html.spec.whatwg.org/multipage/parsing.html#encoding-sniffing-algorithm"""
    enc = enc[:m.start()] + repl + enc[m.end():]
enc_p.write_text(enc)

# 2. html_tag.cpp: no-rtti dynamic_cast
ht_p = lh / "src" / "html_tag.cpp"
ht = ht_p.read_text()
ht = ht.replace(
    "if(auto _parent = dynamic_cast<html_tag*>(parent().get()))",
    "if(auto* _par = parent().get(); _par && !_par->is_text() && !_par->is_comment()) if(auto _parent = static_cast<html_tag*>(_par))"
)
ht_p.write_text(ht)

# 3. render_grid.cpp: no-rtti dynamic_pointer_cast
rg_p = lh / "src" / "render_grid.cpp"
rg = rg_p.read_text()
rg = re.sub(
    r"std::dynamic_pointer_cast<render_item_grid>\(([^)]+)\)",
    r"((\1) && ((\1)->css().get_display() == display_grid || (\1)->css().get_display() == display_inline_grid) ? std::static_pointer_cast<render_item_grid>(\1) : std::shared_ptr<render_item_grid>{})",
    rg,
)
rg_p.write_text(rg)

# 4. render_item.cpp: no-rtti typeid
ri_p = lh / "src" / "render_item.cpp"
ri = ri_p.read_text()
ri = ri.replace("std::string(typeid(*this).name())", 'std::string("render_item")')
ri_p.write_text(ri)

# 5. css_length.cpp: replace ostringstream with snprintf
cl_p = lh / "src" / "css_length.cpp"
cl = cl_p.read_text()
cl = cl.replace("#include <sstream>", "#include <cstdio>")
cl = cl.replace(
    """                std::ostringstream text;
                text << std::setprecision(std::numeric_limits<double>::max_digits10) << value << suffix;
                return text.str();""",
    """                char nbuf[64];
                snprintf(nbuf, sizeof(nbuf), "%.6g", static_cast<double>(value));
                return std::string(nbuf) + std::string(suffix);"""
)
cl_p.write_text(cl)

# 6. url.cpp: replace stringstream/ostringstream with std::string ops
ur_p = lh / "src" / "url.cpp"
ur = ur_p.read_text()
ur = ur.replace("#include <sstream>\n", "").replace("#include <iomanip>\n", "")
old_ctor = """        std::stringstream tss;

        if(!scheme_.empty())
        {
            tss << scheme_ << ":";
        }
        if(!authority_.empty())
        {
            tss << "//" << authority_;
        }
        if(!path_.empty())
        {
            tss << path_;
        }
        if(!query_.empty())
        {
            tss << "?" << query_;
        }
        if(!fragment_.empty())
        {
            tss << "#" << fragment_;
        }
        str_ = tss.str();"""
new_ctor = """        str_.clear();
        if(!scheme_.empty()) { str_ += scheme_; str_ += ":"; }
        if(!authority_.empty()) { str_ += "//"; str_ += authority_; }
        if(!path_.empty()) { str_ += path_; }
        if(!query_.empty()) { str_ += "?"; str_ += query_; }
        if(!fragment_.empty()) { str_ += "#"; str_ += fragment_; }"""
old_enc = """        std::ostringstream encoded;
        encoded << std::hex << std::uppercase;

        for(unsigned char c : str)
        {
            if(isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~')
            {
                encoded << c;
            } else
            {
                encoded << '%' << std::setw(2) << static_cast<int>(c);
            }
        }

        return encoded.str();"""
new_enc = """        static const char hex[] = "0123456789ABCDEF";
        std::string encoded;
        for(unsigned char c : str)
        {
            if(isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~')
            {
                encoded.push_back(static_cast<char>(c));
            } else
            {
                encoded.push_back('%');
                encoded.push_back(hex[(c >> 4) & 0xF]);
                encoded.push_back(hex[c & 0xF]);
            }
        }
        return encoded;"""
ur = ur.replace(old_ctor, new_ctor).replace(old_enc, new_enc)
ur_p.write_text(ur)

print("Patched v4 clean!")
PYEOF
  touch "$SRC_ROOT/.patched_v4"
fi

LH="$SRC_ROOT/litehtml"
BR="$SRC_ROOT/browser"
COMPAT="$ROOT/novaos_scratch/third_party/litehtml_compat"

GCC_VER=$(g++ -dumpversion | cut -d. -f1)
if [ "$ARCH_BITS" = "32" ]; then
  INC32="/tmp/novaos_inc32"
  mkdir -p "$INC32/gnu"
  touch "$INC32/gnu/stubs-32.h"
  ARCH_C="-m32 -isystem $INC32 -isystem /usr/include/x86_64-linux-gnu"
  ARCH_CXX="-m32 -isystem $INC32 -isystem /usr/include/x86_64-linux-gnu/c++/${GCC_VER} -isystem /usr/include/x86_64-linux-gnu"
else
  ARCH_C="-m64 -mno-red-zone"
  ARCH_CXX="-m64 -mno-red-zone"
fi

CFLAGS="$ARCH_C -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 -fno-stack-protector -fPIC -fvisibility=hidden -fno-plt -Os -D_GNU_SOURCE -I$LH/src/gumbo/src -I$LH/src/gumbo/include -I$LH/include"
CXXFLAGS="$ARCH_CXX -std=c++17 -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 -fno-exceptions -fno-rtti -fno-threadsafe-statics -fno-stack-protector -fPIC -fvisibility=hidden -fno-plt -Os -I$LH/include -I$LH/include/litehtml -I$LH/src/gumbo/src -I$LH/src/gumbo/include -I$BR"

cp -f "$ROOT/port/browser/"* "$SRC_ROOT/browser/"
rm -f "$OUT/browser_bridge.o" "$OUT/nova_container.o" "$OUT/nova_litehtml_rt.o" "$OUT/nova_lh_c_extras.o"

echo "=== Compiling Gumbo + LiteHTML + Bridge + Runtime ==="
for f in "$LH"/src/gumbo/src/*.c; do
  b=$(basename "$f" .c)
  if [ ! -f "$OUT/gumbo_${b}.o" ]; then
    echo "CC gumbo/$b.c"
    gcc $CFLAGS -c "$f" -o "$OUT/gumbo_${b}.o"
  fi
done

for f in "$LH"/src/*.cpp "$BR"/browser_bridge.cpp "$BR"/nova_container.cpp; do
  b=$(basename "$f" .cpp)
  if [ ! -f "$OUT/${b}.o" ]; then
    echo "CXX $b.cpp"
    g++ $CXXFLAGS -c "$f" -o "$OUT/${b}.o"
  fi
done

g++ $CXXFLAGS -c "$COMPAT/nova_litehtml_rt.cpp" -o "$OUT/nova_litehtml_rt.o"
gcc $ARCH_C -ffreestanding -nostdlib -fno-builtin -fno-stack-protector -fPIC -fvisibility=hidden -fno-plt \
  -U__linux__ -U__gnu_linux__ -U__GLIBC__ -U__unix__ -U__unix -Uunix -Os \
  -I"$ROOT/novaos_scratch/include" -I"$ROOT/novaos_scratch/third_party/duktape/compat" \
  -I"$ROOT/novaos_scratch/third_party/duktape" \
  -c "$COMPAT/nova_lh_c_extras.c" -o "$OUT/nova_lh_c_extras.o"

# Extract pure container node helpers (zero exceptions / zero libc deps) from libstdc++.a (64-bit)
# For 32-bit, nova_litehtml_rt.cpp provides those Rb_tree / List_node_base helpers directly.
if [ "$ARCH_BITS" = "64" ]; then
  (cd "$OUT" && ar x "/usr/lib/gcc/x86_64-linux-gnu/${GCC_VER}/libstdc++.a" tree.o list.o)
fi

echo "=== Archiving liblitehtml_nova.a ==="
rm -f "$OUT/hook_stub."* "$OUT/nova_duk_libc.o" "$OUT/lh_probe"*
ar rcs "$OUT/liblitehtml_nova.a" "$OUT"/*.o
ls -lh "$OUT/liblitehtml_nova.a"

echo "=== Link test (PIE + nova_duk_libc.c + stub hooks) ==="
DK="$ROOT/novaos_scratch/third_party/duktape"
PROBE="/var/tmp/lh_probe_${ARCH_BITS}"
mkdir -p "$PROBE"
gcc $ARCH_C -ffreestanding -nostdlib -fno-stack-protector -fPIC -fvisibility=hidden -fno-plt \
  -U__linux__ -U__gnu_linux__ -U__GLIBC__ -U__unix__ -U__unix -Uunix -Os \
  -I"$ROOT/novaos_scratch/include" -I"$DK/compat" -I"$DK" \
  -c "$DK/nova_duk_libc.c" -o "$PROBE/nova_duk_libc.o"

cat > "$PROBE/hook_stub.c" << 'EOF'
#include <stdint.h>
#include <stddef.h>
extern int browser_init(uint32_t, uint32_t);
extern int browser_load_html(const char *, const char *);
void _start(void) { browser_init(944, 530); browser_load_html("<h1>Hi</h1>", ""); }
char *https_fetch(const char *u, size_t *l) { (void)u; (void)l; return 0; }
void draw_rect(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t c) { (void)x;(void)y;(void)w;(void)h;(void)c; }
void draw_rect_r(int32_t x, int32_t y, int32_t w, int32_t h, int32_t tl, int32_t tr, int32_t br, int32_t bl, uint32_t c) { (void)x;(void)y;(void)w;(void)h;(void)tl;(void)tr;(void)br;(void)bl;(void)c; }
void draw_border_r(int32_t x, int32_t y, int32_t w, int32_t h, int32_t bt, int32_t bb, int32_t bl, int32_t br, int32_t rtl, int32_t rtr, int32_t rbr, int32_t rbl, uint32_t ct, uint32_t cb, uint32_t cl, uint32_t cr) { (void)x;(void)y;(void)w;(void)h;(void)bt;(void)bb;(void)bl;(void)br;(void)rtl;(void)rtr;(void)rbr;(void)rbl;(void)ct;(void)cb;(void)cl;(void)cr; }
void draw_text(int32_t x, int32_t y, const char *t, uint32_t c, uint32_t s) { (void)x;(void)y;(void)t;(void)c;(void)s; }
void draw_text_w(int32_t x, int32_t y, const char *t, uint32_t c, uint32_t s, int32_t w, int32_t i) { (void)x;(void)y;(void)t;(void)c;(void)s;(void)w;(void)i; }
int32_t measure_text(const char *t, uint32_t s) { (void)t;(void)s; return 0; }
int32_t measure_text_w(const char *t, uint32_t s, int32_t w, int32_t i) { (void)t;(void)s;(void)w;(void)i; return 0; }
void draw_image(int32_t x, int32_t y, int32_t w, int32_t h, const uint32_t *p) { (void)x;(void)y;(void)w;(void)h;(void)p; }
void draw_image_scaled(int32_t x, int32_t y, int32_t dw, int32_t dh, int32_t sw, int32_t sh, const uint32_t *p) { (void)x;(void)y;(void)dw;(void)dh;(void)sw;(void)sh;(void)p; }
uint32_t *image_fetch_decode(const char *u, int32_t *w, int32_t *h) { (void)u;(void)w;(void)h; return 0; }
void set_clip_rect(int32_t x, int32_t y, int32_t w, int32_t h) { (void)x;(void)y;(void)w;(void)h; }
void set_page_title(const char *t) { (void)t; }
EOF
gcc $ARCH_C -ffreestanding -nostdlib -fPIC -fvisibility=hidden -fno-plt -c "$PROBE/hook_stub.c" -o "$PROBE/hook_stub.o"

gcc $ARCH_C -nostdlib -pie -fPIC -fvisibility=hidden \
  -Wl,-Bsymbolic -Wl,-e,_start -Wl,-z,norelro -Wl,--gc-sections \
  "$PROBE/hook_stub.o" "$PROBE/nova_duk_libc.o" \
  -Wl,--start-group "$OUT/liblitehtml_nova.a" -Wl,--end-group \
  -o "$PROBE/lh_probe.elf"

strip --strip-unneeded "$PROBE/lh_probe.elf" -o "$PROBE/lh_probe_stripped.elf"
ls -lh "$PROBE/lh_probe.elf" "$PROBE/lh_probe_stripped.elf"
readelf -r "$PROBE/lh_probe_stripped.elf" | grep -v -E 'R_X86_64_RELATIVE|R_386_RELATIVE|Relocation section|^ Offset' | head -n 30 || true
readelf -d "$PROBE/lh_probe_stripped.elf" | grep -E 'TEXTREL|NEEDED' || echo "CLEAN: zero TEXTREL, zero NEEDED!"

