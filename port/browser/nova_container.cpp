#include "nova_container.h"
#include <cstring>

namespace nova {

NovaContainer::NovaContainer(uint32_t viewport_w, uint32_t viewport_h)
    : m_vp_w(viewport_w ? viewport_w : 1024),
      m_vp_h(viewport_h ? viewport_h : 768) {
}

void NovaContainer::set_viewport(uint32_t w, uint32_t h) {
    if (w) m_vp_w = w;
    if (h) m_vp_h = h;
}

uint32_t NovaContainer::to_argb(const litehtml::web_color& c) {
    return (static_cast<uint32_t>(c.alpha) << 24) |
           (static_cast<uint32_t>(c.red)   << 16) |
           (static_cast<uint32_t>(c.green) << 8)  |
            static_cast<uint32_t>(c.blue);
}

std::string NovaContainer::resolve_url(const char* url, const char* base_url) const {
    if (!url || !*url) return {};
    std::string u(url);
    if (u.find("://") != std::string::npos || u.rfind("data:", 0) == 0) {
        return u;
    }
    const std::string& base = (base_url && *base_url) ? std::string(base_url) : m_base_url;
    if (base.empty()) return u;

    if (u.rfind("//", 0) == 0) {
        size_t pos = base.find("://");
        if (pos != std::string::npos) {
            return base.substr(0, pos + 1) + u;
        }
        return "https:" + u;
    }
    if (u[0] == '/') {
        size_t scheme = base.find("://");
        if (scheme != std::string::npos) {
            size_t slash = base.find('/', scheme + 3);
            if (slash != std::string::npos) {
                return base.substr(0, slash) + u;
            }
            return base + u;
        }
        return u;
    }
    size_t last_slash = base.rfind('/');
    if (last_slash != std::string::npos) {
        return base.substr(0, last_slash + 1) + u;
    }
    return base + "/" + u;
}

/* =========================================================================
 * Font Management
 * ========================================================================= */
static uint8_t match_font_family(const std::string& fam_list) {
    if (fam_list.empty()) return 0;
    std::string lo;
    lo.reserve(fam_list.size());
    for (unsigned char c : fam_list) {
        lo.push_back((c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : static_cast<char>(c));
    }
    size_t pos = 0;
    while (pos < lo.size()) {
        size_t comma = lo.find(',', pos);
        std::string tok = (comma == std::string::npos) ? lo.substr(pos) : lo.substr(pos, comma - pos);
        pos = (comma == std::string::npos) ? lo.size() : (comma + 1);
        /* Strip whitespace and quotes */
        size_t a = 0, b = tok.size();
        while (a < b && (tok[a] == ' ' || tok[a] == '\t' || tok[a] == '"' || tok[a] == '\'')) a++;
        while (b > a && (tok[b - 1] == ' ' || tok[b - 1] == '\t' || tok[b - 1] == '"' || tok[b - 1] == '\'')) b--;
        std::string f = tok.substr(a, b - a);
        if (f.empty()) continue;

        if (f.find("arial narrow") != std::string::npos || f.find("condensed") != std::string::npos ||
            f == "impact" || f == "oswald" || f == "anton" || f == "bebas neue") return 8;
        if (f.find("light") != std::string::npos || f.find("thin") != std::string::npos ||
            f.find("ultralight") != std::string::npos) return 10;
        if (f == "arial" || f == "helvetica" || f == "helvetica neue" || f == "liberation sans" ||
            f == "arimo" || f == "nimbus sans") return 1;
        if (f == "times new roman" || f == "times" || f == "liberation serif" || f == "tinos" ||
            f == "nimbus roman") return 2;
        if (f == "courier new" || f == "courier" || f == "liberation mono" || f == "cousine" ||
            f == "nimbus mono") return 3;
        if (f == "segoe ui" || f == "calibri" || f == "carlito" || f == "trebuchet ms" ||
            f == "open sans" || f == "system-ui" || f == "-apple-system" || f == "blinkmacsystemfont" ||
            f == "ubuntu" || f == "lato" || f == "noto sans" || f == "source sans pro") return 4;
        if (f == "georgia" || f == "cambria" || f == "caladea" || f == "palatino" ||
            f == "palatino linotype" || f == "garamond" || f == "baskerville" || f == "merriweather" ||
            f == "playfair display" || f == "lora" || f == "pt serif") return 5;
        if (f == "roboto" || f == "inter" || f == "mona sans" || f == "hubot sans" ||
            f == "poppins" || f == "montserrat" || f == "nunito" || f == "rubik" || f == "dm sans" ||
            f == "work sans" || f == "mulish") return 6;
        if (f == "consolas" || f == "dejavu sans mono" || f == "monaco" || f == "menlo" ||
            f == "fira code" || f == "jetbrains mono" || f == "source code pro" || f == "sfmono-regular" ||
            f == "cascadia code" || f == "cascadia mono" || f == "inconsolata" || f == "ubuntu mono" ||
            f == "ui-monospace" || f == "monospace") return 7;
        if (f == "dejavu serif" || f == "bookman" || f == "rockwell") return 9;
        if (f == "novasans" || f == "dejavu sans" || f == "verdana" || f == "tahoma" ||
            f == "geneva" || f == "lucida sans" || f == "lucida grande") return 0;
        if (f == "serif") return 2;
        if (f == "sans-serif") return 6;
        if (f == "fantasy") return 8;
    }
    return 0;
}

litehtml::uint_ptr NovaContainer::create_font(const litehtml::font_description& descr,
                                              const litehtml::document* /*doc*/,
                                              litehtml::font_metrics* fm) {
    uint32_t sz = static_cast<uint32_t>(descr.size.value() > 0.0f ? descr.size.value() : 16.0f);
    if (sz < 8) sz = 8;

    auto* f = static_cast<NovaFont*>(::malloc(sizeof(NovaFont)));
    if (!f) return 0;
    f->size_px   = sz;
    f->weight    = descr.weight;
    f->italic    = (descr.style == litehtml::font_style_italic);
    f->family_id = match_font_family(descr.family);

    if (fm) {
        int ascent  = static_cast<int>((sz * 93 + 50) / 100);
        int descent = static_cast<int>((sz * 24 + 50) / 100);
        if (descent < 2) descent = 2;
        int line_h  = ascent + descent;
        int32_t flags = (f->italic ? 1 : 0) | (static_cast<int32_t>(f->family_id) << 4);
        fm->font_size   = litehtml::pixel_t(static_cast<float>(sz));
        fm->height      = litehtml::pixel_t(static_cast<float>(line_h));
        fm->ascent      = litehtml::pixel_t(ascent);
        fm->descent     = litehtml::pixel_t(descent);
        fm->x_height    = litehtml::pixel_t(static_cast<float>((sz * 55) / 100));
        fm->ch_width    = litehtml::pixel_t(static_cast<float>(::measure_text_w("0", sz, descr.weight, flags)));
        fm->draw_spaces = true;
    }
    return reinterpret_cast<litehtml::uint_ptr>(f);
}

void NovaContainer::delete_font(litehtml::uint_ptr hFont) {
    if (hFont) {
        ::free(reinterpret_cast<void*>(hFont));
    }
}

litehtml::pixel_t NovaContainer::text_width(const char* text, litehtml::uint_ptr hFont) {
    if (!text || !*text) return 0;
    uint32_t sz = 16;
    int32_t  wt = 400;
    int32_t  it = 0;
    if (hFont) {
        const NovaFont* nf = reinterpret_cast<const NovaFont*>(hFont);
        sz = nf->size_px;
        wt = nf->weight;
        it = (nf->italic ? 1 : 0) | (static_cast<int32_t>(nf->family_id) << 4);
    }
    int32_t w = ::measure_text_w(text, sz, wt, it);
    if (w >= 0) return static_cast<litehtml::pixel_t>(static_cast<float>(w));
    uint32_t char_w = (sz * 8) / 16;
    if (char_w < 5) char_w = 5;
    size_t len = std::strlen(text);
    return static_cast<litehtml::pixel_t>(static_cast<float>(len * char_w));
}

void NovaContainer::draw_text(litehtml::uint_ptr /*hdc*/, const char* text,
                              litehtml::uint_ptr hFont, litehtml::web_color color,
                              const litehtml::position& pos) {
    if (!text || !*text || color.alpha == 0) return;
    uint32_t sz = 16;
    int32_t  wt = 400;
    int32_t  it = 0;
    if (hFont) {
        const NovaFont* nf = reinterpret_cast<const NovaFont*>(hFont);
        sz = nf->size_px;
        wt = nf->weight;
        it = (nf->italic ? 1 : 0) | (static_cast<int32_t>(nf->family_id) << 4);
    }
    ::draw_text_w(static_cast<int32_t>(pos.x),
                  static_cast<int32_t>(pos.y),
                  text,
                  to_argb(color),
                  sz,
                  wt,
                  it);
}

litehtml::pixel_t NovaContainer::pt_to_px(float pt) const {
    return static_cast<litehtml::pixel_t>((pt * 96.0f) / 72.0f);
}

litehtml::pixel_t NovaContainer::get_default_font_size() const {
    return static_cast<litehtml::pixel_t>(16);
}

const char* NovaContainer::get_default_font_name() const {
    return "NovaSans";
}

/* =========================================================================
 * Backgrounds, Images & Borders
 * ========================================================================= */
void NovaContainer::draw_list_marker(litehtml::uint_ptr /*hdc*/,
                                     const litehtml::list_marker& marker) {
    if (marker.color.alpha == 0) return;
    int32_t x = static_cast<int32_t>(marker.pos.x);
    int32_t y = static_cast<int32_t>(marker.pos.y);
    int32_t w = static_cast<int32_t>(marker.pos.width);
    int32_t h = static_cast<int32_t>(marker.pos.height);
    if (w < 4) w = 4;
    if (h < 4) h = 4;
    ::draw_rect(x, y, w, h, to_argb(marker.color));
}

void NovaContainer::clear_image_cache() {
    for (auto& e : m_images) {
        if (e.pixels) {
            ::free(e.pixels);
            e.pixels = nullptr;
        }
    }
    m_images.clear();
}

const ImageCacheEntry* NovaContainer::find_or_load_image(const char* src, const char* baseurl) {
    if (!src || !*src) return nullptr;
    std::string full = resolve_url(src, baseurl);
    if (full.empty()) return nullptr;
    for (const auto& e : m_images) {
        if (e.url == full) return e.pixels ? &e : nullptr;
    }
    if (m_images.size() >= 24) return nullptr;
    int32_t w = 0, h = 0;
    uint32_t* px = ::image_fetch_decode(full.c_str(), &w, &h);
    ImageCacheEntry ent{ full, (px && w > 0) ? w : 0, (px && h > 0) ? h : 0, px };
    m_images.push_back(ent);
    return ent.pixels ? &m_images.back() : nullptr;
}

void NovaContainer::load_image(const char* src, const char* baseurl, bool /*redraw_on_ready*/) {
    find_or_load_image(src, baseurl);
}

void NovaContainer::get_image_size(const char* src, const char* baseurl, litehtml::size& sz) {
    const ImageCacheEntry* e = find_or_load_image(src, baseurl);
    if (e && e->w > 0 && e->h > 0) {
        sz.width  = litehtml::pixel_t(static_cast<float>(e->w));
        sz.height = litehtml::pixel_t(static_cast<float>(e->h));
    } else {
        sz.width  = 0;
        sz.height = 0;
    }
}

void NovaContainer::draw_background(litehtml::uint_ptr /*hdc*/,
                                    const litehtml::background_layer& layer,
                                    const litehtml::web_color& color) {
    if (color.alpha == 0) return;
    int32_t x = static_cast<int32_t>(layer.border_box.x);
    int32_t y = static_cast<int32_t>(layer.border_box.y);
    int32_t w = static_cast<int32_t>(layer.border_box.width);
    int32_t h = static_cast<int32_t>(layer.border_box.height);
    if (w <= 0 || h <= 0) return;
    int32_t rtl = static_cast<int32_t>(layer.border_radius.top_left_x);
    int32_t rtr = static_cast<int32_t>(layer.border_radius.top_right_x);
    int32_t rbr = static_cast<int32_t>(layer.border_radius.bottom_right_x);
    int32_t rbl = static_cast<int32_t>(layer.border_radius.bottom_left_x);
    if (rtl > 0 || rtr > 0 || rbr > 0 || rbl > 0) {
        ::draw_rect_r(x, y, w, h, rtl, rtr, rbr, rbl, to_argb(color));
    } else {
        ::draw_rect(x, y, w, h, to_argb(color));
    }
}

void NovaContainer::draw_solid_fill(litehtml::uint_ptr hdc,
                                    const litehtml::background_layer& layer,
                                    const litehtml::web_color& color) {
    draw_background(hdc, layer, color);
}

void NovaContainer::draw_image(litehtml::uint_ptr /*hdc*/,
                               const litehtml::background_layer& layer,
                               const std::string& url,
                               const std::string& base_url) {
    const ImageCacheEntry* e = find_or_load_image(url.c_str(), base_url.c_str());
    if (!e || !e->pixels || e->w <= 0 || e->h <= 0) return;

    int32_t x = static_cast<int32_t>(layer.origin_box.x);
    int32_t y = static_cast<int32_t>(layer.origin_box.y);
    int32_t w = static_cast<int32_t>(layer.origin_box.width);
    int32_t h = static_cast<int32_t>(layer.origin_box.height);
    if (w > 0 && h > 0 && (w != e->w || h != e->h)) {
        ::draw_image_scaled(x, y, w, h, e->w, e->h, e->pixels);
    } else {
        ::draw_image(x, y, e->w, e->h, e->pixels);
    }
}

static uint32_t sample_stops(const std::vector<litehtml::background_layer::color_point>& pts, float t) {
    if (pts.empty()) return 0;
    if (t <= pts.front().offset || pts.size() == 1) {
        const auto& c = pts.front().color;
        return (static_cast<uint32_t>(c.alpha) << 24) | (static_cast<uint32_t>(c.red) << 16) |
               (static_cast<uint32_t>(c.green) << 8) | static_cast<uint32_t>(c.blue);
    }
    if (t >= pts.back().offset) {
        const auto& c = pts.back().color;
        return (static_cast<uint32_t>(c.alpha) << 24) | (static_cast<uint32_t>(c.red) << 16) |
               (static_cast<uint32_t>(c.green) << 8) | static_cast<uint32_t>(c.blue);
    }
    for (size_t i = 1; i < pts.size(); i++) {
        if (t <= pts[i].offset) {
            float span = pts[i].offset - pts[i - 1].offset;
            float u = (span > 1e-5f) ? ((t - pts[i - 1].offset) / span) : 0.0f;
            const auto& c0 = pts[i - 1].color;
            const auto& c1 = pts[i].color;
            uint32_t a = static_cast<uint32_t>(c0.alpha + (c1.alpha - c0.alpha) * u);
            uint32_t r = static_cast<uint32_t>(c0.red   + (c1.red   - c0.red)   * u);
            uint32_t g = static_cast<uint32_t>(c0.green + (c1.green - c0.green) * u);
            uint32_t b = static_cast<uint32_t>(c0.blue  + (c1.blue  - c0.blue)  * u);
            return (a << 24) | (r << 16) | (g << 8) | b;
        }
    }
    return 0;
}

static bool point_in_rrect(int px, int py, int w, int h, int r) {
    if (r <= 0) return true;
    if (px >= r && px <= w - 1 - r) return true;
    if (py >= r && py <= h - 1 - r) return true;
    int cx = (px < r) ? r : (w - 1 - r);
    int cy = (py < r) ? r : (h - 1 - r);
    int dx = px - cx, dy = py - cy;
    return dx * dx + dy * dy <= r * r;
}

void NovaContainer::draw_linear_gradient(litehtml::uint_ptr hdc,
                                         const litehtml::background_layer& layer,
                                         const litehtml::background_layer::linear_gradient& gradient) {
    if (gradient.color_points.empty()) return;
    int32_t x = static_cast<int32_t>(layer.border_box.x);
    int32_t y = static_cast<int32_t>(layer.border_box.y);
    int32_t w = static_cast<int32_t>(layer.border_box.width);
    int32_t h = static_cast<int32_t>(layer.border_box.height);
    if (w <= 0 || h <= 0) return;
    if (w > 1200 || h > 900 || gradient.color_points.size() == 1) {
        draw_background(hdc, layer, gradient.color_points.front().color);
        return;
    }
    uint32_t* buf = static_cast<uint32_t*>(::malloc(static_cast<size_t>(w) * static_cast<size_t>(h) * 4));
    if (!buf) {
        draw_background(hdc, layer, gradient.color_points.front().color);
        return;
    }
    float vx = gradient.end.x - gradient.start.x;
    float vy = gradient.end.y - gradient.start.y;
    float len2 = vx * vx + vy * vy;
    if (len2 < 1e-4f) { vx = 0.0f; vy = static_cast<float>(h); len2 = vy * vy; }
    int r = static_cast<int>(layer.border_radius.top_left_x);
    if (r > w / 2) r = w / 2;
    if (r > h / 2) r = h / 2;
    for (int py = 0; py < h; py++) {
        float gy = static_cast<float>(y + py) - gradient.start.y;
        uint32_t* row = buf + static_cast<size_t>(py) * static_cast<size_t>(w);
        for (int px = 0; px < w; px++) {
            if (!point_in_rrect(px, py, w, h, r)) { row[px] = 0; continue; }
            float gx = static_cast<float>(x + px) - gradient.start.x;
            float t = (gx * vx + gy * vy) / len2;
            row[px] = sample_stops(gradient.color_points, t);
        }
    }
    ::draw_image(x, y, w, h, buf);
    ::free(buf);
}

void NovaContainer::draw_radial_gradient(litehtml::uint_ptr hdc,
                                         const litehtml::background_layer& layer,
                                         const litehtml::background_layer::radial_gradient& gradient) {
    if (gradient.color_points.empty()) return;
    int32_t x = static_cast<int32_t>(layer.border_box.x);
    int32_t y = static_cast<int32_t>(layer.border_box.y);
    int32_t w = static_cast<int32_t>(layer.border_box.width);
    int32_t h = static_cast<int32_t>(layer.border_box.height);
    if (w <= 0 || h <= 0) return;
    if (w > 1200 || h > 900 || gradient.radius.x <= 0.1f || gradient.radius.y <= 0.1f) {
        draw_background(hdc, layer, gradient.color_points.front().color);
        return;
    }
    uint32_t* buf = static_cast<uint32_t*>(::malloc(static_cast<size_t>(w) * static_cast<size_t>(h) * 4));
    if (!buf) {
        draw_background(hdc, layer, gradient.color_points.front().color);
        return;
    }
    int r = static_cast<int>(layer.border_radius.top_left_x);
    for (int py = 0; py < h; py++) {
        float dy = (static_cast<float>(y + py) - gradient.position.y) / gradient.radius.y;
        uint32_t* row = buf + static_cast<size_t>(py) * static_cast<size_t>(w);
        for (int px = 0; px < w; px++) {
            if (!point_in_rrect(px, py, w, h, r)) { row[px] = 0; continue; }
            float dx = (static_cast<float>(x + px) - gradient.position.x) / gradient.radius.x;
            float dist = std::sqrt(dx * dx + dy * dy);
            row[px] = sample_stops(gradient.color_points, dist);
        }
    }
    ::draw_image(x, y, w, h, buf);
    ::free(buf);
}

void NovaContainer::draw_conic_gradient(litehtml::uint_ptr hdc,
                                        const litehtml::background_layer& layer,
                                        const litehtml::background_layer::conic_gradient& gradient) {
    if (!gradient.color_points.empty()) {
        draw_background(hdc, layer, gradient.color_points.front().color);
    }
}

void NovaContainer::draw_borders(litehtml::uint_ptr /*hdc*/,
                                 const litehtml::borders& borders,
                                 const litehtml::position& draw_pos,
                                 bool /*root*/) {
    int32_t x = static_cast<int32_t>(draw_pos.x);
    int32_t y = static_cast<int32_t>(draw_pos.y);
    int32_t w = static_cast<int32_t>(draw_pos.width);
    int32_t h = static_cast<int32_t>(draw_pos.height);
    if (w <= 0 || h <= 0) return;

    int32_t bt = static_cast<int32_t>(borders.top.width);
    int32_t bb = static_cast<int32_t>(borders.bottom.width);
    int32_t bl = static_cast<int32_t>(borders.left.width);
    int32_t br = static_cast<int32_t>(borders.right.width);
    uint32_t ct = (bt > 0 && borders.top.style > litehtml::border_style_hidden) ? to_argb(borders.top.color) : 0;
    uint32_t cb = (bb > 0 && borders.bottom.style > litehtml::border_style_hidden) ? to_argb(borders.bottom.color) : 0;
    uint32_t cl = (bl > 0 && borders.left.style > litehtml::border_style_hidden) ? to_argb(borders.left.color) : 0;
    uint32_t cr = (br > 0 && borders.right.style > litehtml::border_style_hidden) ? to_argb(borders.right.color) : 0;

    int32_t rtl = static_cast<int32_t>(borders.radius.top_left_x);
    int32_t rtr = static_cast<int32_t>(borders.radius.top_right_x);
    int32_t rbr = static_cast<int32_t>(borders.radius.bottom_right_x);
    int32_t rbl = static_cast<int32_t>(borders.radius.bottom_left_x);
    if (rtl > 0 || rtr > 0 || rbr > 0 || rbl > 0) {
        ::draw_border_r(x, y, w, h, bt, bb, bl, br, rtl, rtr, rbr, rbl, ct, cb, cl, cr);
        return;
    }

    if (ct && (ct >> 24) > 0) ::draw_rect(x, y, w, bt, ct);
    if (cb && (cb >> 24) > 0) ::draw_rect(x, y + h - bb, w, bb, cb);
    if (cl && (cl >> 24) > 0) ::draw_rect(x, y, bl, h, cl);
    if (cr && (cr >> 24) > 0) ::draw_rect(x + w - br, y, br, h, cr);
}

/* =========================================================================
 * Document, CSS Import, Clipping & Click Callbacks
 * ========================================================================= */
void NovaContainer::set_caption(const char* caption) {
    if (caption && *caption) ::set_page_title(caption);
}

void NovaContainer::set_base_url(const char* base_url) {
    m_base_url = base_url ? base_url : "";
}

void NovaContainer::link(const std::shared_ptr<litehtml::document>& /*doc*/,
                         const litehtml::element::ptr& /*el*/) {
}

void NovaContainer::on_anchor_click(const char* url, const litehtml::element::ptr& /*el*/) {
    if (url && *url) {
        m_pending_url = resolve_url(url, m_base_url.c_str());
    }
}

void NovaContainer::on_mouse_event(const litehtml::element::ptr& /*el*/,
                                   litehtml::mouse_event /*event*/) {
}

void NovaContainer::set_cursor(const char* /*cursor*/) {
}

void NovaContainer::transform_text(std::string& text, litehtml::text_transform tt) {
    if (tt == litehtml::text_transform_uppercase) {
        for (char& ch : text) {
            if (ch >= 'a' && ch <= 'z') ch = static_cast<char>(ch - 'a' + 'A');
        }
    } else if (tt == litehtml::text_transform_lowercase) {
        for (char& ch : text) {
            if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
        }
    } else if (tt == litehtml::text_transform_capitalize) {
        bool cap_next = true;
        for (char& ch : text) {
            if (ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r') {
                cap_next = true;
            } else if (cap_next) {
                if (ch >= 'a' && ch <= 'z') ch = static_cast<char>(ch - 'a' + 'A');
                cap_next = false;
            }
        }
    }
}

void NovaContainer::import_css(std::string& text, const std::string& url, std::string& baseurl) {
    std::string full = resolve_url(url.c_str(), baseurl.c_str());
    if (full.empty()) return;

    size_t len = 0;
    char* css_buf = ::https_fetch(full.c_str(), &len);
    if (css_buf) {
        text.assign(css_buf, len ? len : std::strlen(css_buf));
        baseurl = full;
        ::free(css_buf);
    }
}

void NovaContainer::set_clip(const litehtml::position& pos,
                             const litehtml::border_radiuses& /*bdr_radius*/) {
    ClipEntry ce{
        static_cast<int32_t>(pos.x),
        static_cast<int32_t>(pos.y),
        static_cast<int32_t>(pos.width),
        static_cast<int32_t>(pos.height)
    };
    if (!m_clip_stack.empty()) {
        const ClipEntry& prev = m_clip_stack.back();
        int32_t x1 = (ce.x > prev.x) ? ce.x : prev.x;
        int32_t y1 = (ce.y > prev.y) ? ce.y : prev.y;
        int32_t x2 = ((ce.x + ce.w) < (prev.x + prev.w)) ? (ce.x + ce.w) : (prev.x + prev.w);
        int32_t y2 = ((ce.y + ce.h) < (prev.y + prev.h)) ? (ce.y + ce.h) : (prev.y + prev.h);
        ce.x = x1;
        ce.y = y1;
        ce.w = (x2 > x1) ? (x2 - x1) : 0;
        ce.h = (y2 > y1) ? (y2 - y1) : 0;
    }
    m_clip_stack.push_back(ce);
    ::set_clip_rect(ce.x, ce.y, ce.w, ce.h);
}

void NovaContainer::del_clip() {
    if (!m_clip_stack.empty()) {
        m_clip_stack.pop_back();
    }
    if (!m_clip_stack.empty()) {
        const ClipEntry& top = m_clip_stack.back();
        ::set_clip_rect(top.x, top.y, top.w, top.h);
    } else {
        ::set_clip_rect(0, 0, static_cast<int32_t>(m_vp_w), static_cast<int32_t>(m_vp_h));
    }
}

void NovaContainer::get_viewport(litehtml::position& viewport) const {
    viewport.x      = 0;
    viewport.y      = 0;
    viewport.width  = litehtml::pixel_t(static_cast<float>(m_vp_w));
    viewport.height = litehtml::pixel_t(static_cast<float>(m_vp_h));
}

litehtml::element::ptr NovaContainer::create_element(const char* /*tag_name*/,
                                                     const litehtml::string_map& /*attributes*/,
                                                     const std::shared_ptr<litehtml::document>& /*doc*/) {
    return nullptr;
}

void NovaContainer::get_media_features(litehtml::media_features& media) const {
    media.type          = litehtml::media_type_screen;
    media.width         = litehtml::pixel_t(static_cast<float>(m_vp_w));
    media.height        = litehtml::pixel_t(static_cast<float>(m_vp_h));
    media.device_width  = litehtml::pixel_t(static_cast<float>(m_vp_w));
    media.device_height = litehtml::pixel_t(static_cast<float>(m_vp_h));
    media.color         = 8;
    media.color_index   = 0;
    media.monochrome    = 0;
    media.resolution    = 96;
}

void NovaContainer::get_language(std::string& language, std::string& culture) const {
    language = "en";
    culture  = "US";
}

} // namespace nova
