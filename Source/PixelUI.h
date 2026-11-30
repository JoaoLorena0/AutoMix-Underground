#pragma once
// Interface "PS1": tudo e desenhado numa tela de baixa resolucao (240x200) e ampliado
// sem suavizacao. Inclui uma fonte bitmap 5x7 e um rasterizador 3D minimo
// (flat shading, z-buffer, vertices "tremidos" no grid de pixels, dithering 15-bit).

#include <juce_graphics/juce_graphics.h>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace amu::px
{

using u32 = uint32_t;
inline u32 rgb (int r, int g, int b) { return 0xff000000u | ((u32) (r & 255) << 16) | ((u32) (g & 255) << 8) | (u32) (b & 255); }
inline int R (u32 c) { return (int) ((c >> 16) & 255); }
inline int G (u32 c) { return (int) ((c >> 8) & 255); }
inline int B (u32 c) { return (int) (c & 255); }
inline u32 mix (u32 a, u32 b, float t)
{
    t = std::fmin (1.0f, std::fmax (0.0f, t));
    return rgb ((int) (R (a) + (R (b) - R (a)) * t), (int) (G (a) + (G (b) - G (a)) * t), (int) (B (a) + (B (b) - B (a)) * t));
}
inline u32 scale (u32 c, float k) { return rgb ((int) std::fmin (255.0f, R (c) * k), (int) std::fmin (255.0f, G (c) * k), (int) std::fmin (255.0f, B (c) * k)); }

inline const int bayer4[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };

// cor com dithering ordenado e reducao para 5 bits por canal (visual PS1)
inline u32 dither15 (float r, float g, float b, int x, int y)
{
    const float d = ((float) bayer4[y & 3][x & 3] / 16.0f - 0.5f) * 8.0f;
    auto q = [d] (float v) { int i = (int) (v + d); i = i < 0 ? 0 : (i > 255 ? 255 : i); return i & 0xF8; };
    return rgb (q (r), q (g), q (b));
}

// ------------------------------------------------------------------ fonte 5x7
inline const uint8_t* glyph (char c)
{
    static const uint8_t blank[7] = { 0 };
    struct G { char c; uint8_t r[7]; };
    static const G font[] = {
        { 'A', { 0x0E,0x11,0x11,0x1F,0x11,0x11,0x11 } }, { 'B', { 0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E } },
        { 'C', { 0x0E,0x11,0x10,0x10,0x10,0x11,0x0E } }, { 'D', { 0x1C,0x12,0x11,0x11,0x11,0x12,0x1C } },
        { 'E', { 0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F } }, { 'F', { 0x1F,0x10,0x10,0x1E,0x10,0x10,0x10 } },
        { 'G', { 0x0E,0x11,0x10,0x17,0x11,0x11,0x0F } }, { 'H', { 0x11,0x11,0x11,0x1F,0x11,0x11,0x11 } },
        { 'I', { 0x0E,0x04,0x04,0x04,0x04,0x04,0x0E } }, { 'J', { 0x07,0x02,0x02,0x02,0x02,0x12,0x0C } },
        { 'K', { 0x11,0x12,0x14,0x18,0x14,0x12,0x11 } }, { 'L', { 0x10,0x10,0x10,0x10,0x10,0x10,0x1F } },
        { 'M', { 0x11,0x1B,0x15,0x15,0x11,0x11,0x11 } }, { 'N', { 0x11,0x11,0x19,0x15,0x13,0x11,0x11 } },
        { 'O', { 0x0E,0x11,0x11,0x11,0x11,0x11,0x0E } }, { 'P', { 0x1E,0x11,0x11,0x1E,0x10,0x10,0x10 } },
        { 'Q', { 0x0E,0x11,0x11,0x11,0x15,0x12,0x0D } }, { 'R', { 0x1E,0x11,0x11,0x1E,0x14,0x12,0x11 } },
        { 'S', { 0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E } }, { 'T', { 0x1F,0x04,0x04,0x04,0x04,0x04,0x04 } },
        { 'U', { 0x11,0x11,0x11,0x11,0x11,0x11,0x0E } }, { 'V', { 0x11,0x11,0x11,0x11,0x11,0x0A,0x04 } },
        { 'W', { 0x11,0x11,0x11,0x15,0x15,0x15,0x0A } }, { 'X', { 0x11,0x11,0x0A,0x04,0x0A,0x11,0x11 } },
        { 'Y', { 0x11,0x11,0x11,0x0A,0x04,0x04,0x04 } }, { 'Z', { 0x1F,0x01,0x02,0x04,0x08,0x10,0x1F } },
        { '0', { 0x0E,0x11,0x13,0x15,0x19,0x11,0x0E } }, { '1', { 0x04,0x0C,0x04,0x04,0x04,0x04,0x0E } },
        { '2', { 0x0E,0x11,0x01,0x02,0x04,0x08,0x1F } }, { '3', { 0x1F,0x02,0x04,0x02,0x01,0x11,0x0E } },
        { '4', { 0x02,0x06,0x0A,0x12,0x1F,0x02,0x02 } }, { '5', { 0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E } },
        { '6', { 0x06,0x08,0x10,0x1E,0x11,0x11,0x0E } }, { '7', { 0x1F,0x01,0x02,0x04,0x08,0x08,0x08 } },
        { '8', { 0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E } }, { '9', { 0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C } },
        { '.', { 0,0,0,0,0,0x0C,0x0C } },            { ',', { 0,0,0,0,0x0C,0x04,0x08 } },
        { '-', { 0,0,0,0x1F,0,0,0 } },               { '+', { 0,0x04,0x04,0x1F,0x04,0x04,0 } },
        { '/', { 0,0x01,0x02,0x04,0x08,0x10,0 } },   { '%', { 0x18,0x19,0x02,0x04,0x08,0x13,0x03 } },
        { ':', { 0,0x0C,0x0C,0,0x0C,0x0C,0 } },      { '(', { 0x02,0x04,0x08,0x08,0x08,0x04,0x02 } },
        { ')', { 0x08,0x04,0x02,0x02,0x02,0x04,0x08 } }, { '!', { 0x04,0x04,0x04,0x04,0x04,0,0x04 } },
        { '?', { 0x0E,0x11,0x01,0x02,0x04,0,0x04 } }, { '|', { 0x04,0x04,0x04,0x04,0x04,0x04,0x04 } },
        { '=', { 0,0,0x1F,0,0x1F,0,0 } },            { '>', { 0x08,0x04,0x02,0x01,0x02,0x04,0x08 } },
        { '<', { 0x02,0x04,0x08,0x10,0x08,0x04,0x02 } }, { '\'', { 0x04,0x04,0x08,0,0,0,0 } },
        { '&', { 0x0C,0x12,0x14,0x08,0x15,0x12,0x0D } }, { '#', { 0x0A,0x0A,0x1F,0x0A,0x1F,0x0A,0x0A } },
        { '^', { 0x04,0x0A,0x11,0,0,0,0 } },        { '_', { 0,0,0,0,0,0,0x1F } },
        { '*', { 0,0x04,0x15,0x0E,0x15,0x04,0 } },   // usado como nota musical/brilho
    };
    if (c >= 'a' && c <= 'z') c = (char) (c - 'a' + 'A');
    for (const auto& g : font) if (g.c == c) return g.r;
    return blank;
}

// ------------------------------------------------------------------ tela de pixels
struct Canvas
{
    int w = 0, h = 0;
    std::vector<u32> px;
    // recorte (para desenhar so dentro da "telinha")
    int cx0 = 0, cy0 = 0, cx1 = 0, cy1 = 0;

    void resize (int W, int H) { w = W; h = H; px.assign ((size_t) (W * H), 0xff000000u); noClip(); }
    void noClip() { cx0 = 0; cy0 = 0; cx1 = w; cy1 = h; }
    void clip (int x, int y, int ww, int hh) { cx0 = std::max (0, x); cy0 = std::max (0, y); cx1 = std::min (w, x + ww); cy1 = std::min (h, y + hh); }

    inline void set (int x, int y, u32 c) { if (x >= cx0 && y >= cy0 && x < cx1 && y < cy1) px[(size_t) (y * w + x)] = c; }
    inline u32 get (int x, int y) const { return (x >= 0 && y >= 0 && x < w && y < h) ? px[(size_t) (y * w + x)] : 0; }
    inline void blend (int x, int y, u32 c, float a) { if (x >= cx0 && y >= cy0 && x < cx1 && y < cy1) px[(size_t) (y * w + x)] = mix (px[(size_t) (y * w + x)], c, a); }

    void fill (int x, int y, int ww, int hh, u32 c) { for (int j = y; j < y + hh; ++j) for (int i = x; i < x + ww; ++i) set (i, j, c); }
    void fillBlend (int x, int y, int ww, int hh, u32 c, float a) { for (int j = y; j < y + hh; ++j) for (int i = x; i < x + ww; ++i) blend (i, j, c, a); }
    void hline (int x0, int x1, int y, u32 c) { for (int x = x0; x <= x1; ++x) set (x, y, c); }
    void vline (int x, int y0, int y1, u32 c) { for (int y = y0; y <= y1; ++y) set (x, y, c); }
    void rect (int x, int y, int ww, int hh, u32 c) { hline (x, x + ww - 1, y, c); hline (x, x + ww - 1, y + hh - 1, c); vline (x, y, y + hh - 1, c); vline (x + ww - 1, y, y + hh - 1, c); }

    void disc (int cx, int cy, float r, u32 c)
    {
        const int ir = (int) std::ceil (r);
        for (int y = -ir; y <= ir; ++y) for (int x = -ir; x <= ir; ++x)
            if ((float) (x * x + y * y) <= r * r + 0.3f) set (cx + x, cy + y, c);
    }
    void ring (int cx, int cy, float r, u32 c)
    {
        const int ir = (int) std::ceil (r);
        for (int y = -ir; y <= ir; ++y) for (int x = -ir; x <= ir; ++x)
        {
            const float d = std::sqrt ((float) (x * x + y * y));
            if (std::fabs (d - r) < 0.55f) set (cx + x, cy + y, c);
        }
    }
    void line (int x0, int y0, int x1, int y1, u32 c)
    {
        int dx = std::abs (x1 - x0), sx = x0 < x1 ? 1 : -1, dy = -std::abs (y1 - y0), sy = y0 < y1 ? 1 : -1, e = dx + dy;
        for (;;) { set (x0, y0, c); if (x0 == x1 && y0 == y1) break; const int e2 = 2 * e; if (e2 >= dy) { e += dy; x0 += sx; } if (e2 <= dx) { e += dx; y0 += sy; } }
    }
    void roundRect (int x, int y, int ww, int hh, int r, u32 c)
    {
        for (int j = 0; j < hh; ++j) for (int i = 0; i < ww; ++i)
        {
            int dx = 0, dy = 0;
            if (i < r) dx = r - i; else if (i >= ww - r) dx = i - (ww - r - 1);
            if (j < r) dy = r - j; else if (j >= hh - r) dy = j - (hh - r - 1);
            if (dx * dx + dy * dy <= r * r) set (x + i, y + j, c);
        }
    }

    static int textWidth (const std::string& s, int sc = 1) { return s.empty() ? 0 : ((int) s.size() * 6 - 1) * sc; }
    void text (int x, int y, const std::string& s, u32 c, int sc = 1)
    {
        for (char ch : s)
        {
            const uint8_t* g = glyph (ch);
            for (int row = 0; row < 7; ++row)
                for (int col = 0; col < 5; ++col)
                    if (g[row] & (0x10 >> col))
                        fill (x + col * sc, y + row * sc, sc, sc, c);
            x += 6 * sc;
        }
    }
    void textShadow (int x, int y, const std::string& s, u32 c, u32 sh, int sc = 1) { text (x + sc, y + sc, s, sh, sc); text (x, y, s, c, sc); }
    void textCentered (int cx, int y, const std::string& s, u32 c, u32 sh, int sc = 1) { textShadow (cx - textWidth (s, sc) / 2, y, s, c, sh, sc); }

    // seta triangular pixelada (dir = -1 esquerda, +1 direita)
    void arrow (int x, int y, int dir, u32 c)
    {
        for (int i = 0; i < 4; ++i)
        {
            const int col = dir > 0 ? x + i : x + 3 - i;
            vline (col, y + i, y + 6 - i, c);
        }
    }

    void toImage (juce::Image& img) const
    {
        if (! img.isValid() || img.getWidth() != w || img.getHeight() != h)
            img = juce::Image (juce::Image::ARGB, w, h, false);
        juce::Image::BitmapData bd (img, juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
                bd.setPixelColour (x, y, juce::Colour (px[(size_t) (y * w + x)]));
    }
};

// ------------------------------------------------------------------ 3D minimo
struct V3
{
    float x = 0, y = 0, z = 0;
    V3 operator+ (V3 o) const { return { x + o.x, y + o.y, z + o.z }; }
    V3 operator- (V3 o) const { return { x - o.x, y - o.y, z - o.z }; }
    V3 operator* (float k) const { return { x * k, y * k, z * k }; }
};
inline float dot (V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 cross (V3 a, V3 b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
inline V3 norm (V3 a) { const float l = std::sqrt (dot (a, a)); return l > 1e-9f ? a * (1.0f / l) : a; }

struct Mesh
{
    std::vector<V3> v;
    std::vector<std::array<int, 3>> f;

    static Mesh icosphere (int subdiv)
    {
        Mesh m;
        const float t = (1.0f + std::sqrt (5.0f)) / 2.0f;
        m.v = { {-1,t,0},{1,t,0},{-1,-t,0},{1,-t,0},{0,-1,t},{0,1,t},{0,-1,-t},{0,1,-t},{t,0,-1},{t,0,1},{-t,0,-1},{-t,0,1} };
        for (auto& p : m.v) p = norm (p);
        m.f = { {0,11,5},{0,5,1},{0,1,7},{0,7,10},{0,10,11},{1,5,9},{5,11,4},{11,10,2},{10,7,6},{7,1,8},
                {3,9,4},{3,4,2},{3,2,6},{3,6,8},{3,8,9},{4,9,5},{2,4,11},{6,2,10},{8,6,7},{9,8,1} };
        for (int s = 0; s < subdiv; ++s)
        {
            std::vector<std::array<int, 3>> nf;
            auto mid = [&] (int a, int b) { m.v.push_back (norm ((m.v[(size_t) a] + m.v[(size_t) b]) * 0.5f)); return (int) m.v.size() - 1; };
            for (auto& tri : m.f)
            {
                const int a = mid (tri[0], tri[1]), b = mid (tri[1], tri[2]), c = mid (tri[2], tri[0]);
                nf.push_back ({ tri[0], a, c }); nf.push_back ({ tri[1], b, a }); nf.push_back ({ tri[2], c, b }); nf.push_back ({ a, b, c });
            }
            m.f = nf;
        }
        return m;
    }
    static Mesh box()
    {
        Mesh m;
        m.v = { {-1,-1,-1},{1,-1,-1},{1,1,-1},{-1,1,-1},{-1,-1,1},{1,-1,1},{1,1,1},{-1,1,1} };
        m.f = { {0,1,2},{0,2,3},{4,6,5},{4,7,6},{0,4,5},{0,5,1},{3,2,6},{3,6,7},{1,5,6},{1,6,2},{0,3,7},{0,7,4} };
        return m;
    }
    // cilindro no eixo Z (de z=-1 a z=1), raio 1
    static Mesh cylinder (int n)
    {
        Mesh m;
        for (int i = 0; i < n; ++i)
        {
            const float a = 2.0f * 3.14159265f * (float) i / (float) n;
            m.v.push_back ({ std::cos (a), std::sin (a), -1 });
            m.v.push_back ({ std::cos (a), std::sin (a), 1 });
        }
        m.v.push_back ({ 0, 0, -1 }); m.v.push_back ({ 0, 0, 1 });
        const int c0 = 2 * n, c1 = 2 * n + 1;
        for (int i = 0; i < n; ++i)
        {
            const int a = 2 * i, b = 2 * ((i + 1) % n);
            m.f.push_back ({ a, b, b + 1 }); m.f.push_back ({ a, b + 1, a + 1 });
            m.f.push_back ({ c0, b, a }); m.f.push_back ({ c1, a + 1, b + 1 });
        }
        return m;
    }
};

struct Xform
{
    V3 s { 1, 1, 1 }, t {};
    float ry = 0, rx = 0, rz = 0;
    V3 apply (V3 p) const
    {
        p = { p.x * s.x, p.y * s.y, p.z * s.z };
        float c = std::cos (rz), n = std::sin (rz);
        p = { p.x * c - p.y * n, p.x * n + p.y * c, p.z };
        c = std::cos (rx); n = std::sin (rx);
        p = { p.x, p.y * c - p.z * n, p.y * n + p.z * c };
        c = std::cos (ry); n = std::sin (ry);
        p = { p.x * c + p.z * n, p.y, -p.x * n + p.z * c };
        return p + t;
    }
};

// Rasterizador: desenha num buffer RGB float do tamanho da "telinha"
class Raster
{
public:
    int W = 0, H = 0;
    std::vector<float> z, col;
    V3 camPos { 0, 1, 4 }, right { 1, 0, 0 }, up { 0, 1, 0 }, fwd { 0, 0, -1 };
    float focal = 100.0f;
    V3 light = norm ({ -0.45f, 0.8f, 0.55f });
    u32 fogColor = rgb (40, 20, 60);
    float fogNear = 4.0f, fogFar = 14.0f;

    void resize (int w, int h) { W = w; H = h; z.assign ((size_t) (w * h), 1e9f); col.assign ((size_t) (w * h * 3), 0.0f); }
    void clear() { std::fill (z.begin(), z.end(), 1e9f); }

    void lookAt (V3 pos, V3 target, float fovDeg)
    {
        camPos = pos;
        fwd = norm (target - pos);
        right = norm (cross (fwd, { 0, 1, 0 }));
        up = cross (right, fwd);
        focal = (H * 0.5f) / std::tan (fovDeg * 0.5f * 3.14159265f / 180.0f);
    }

    // projeta um ponto do mundo; retorna profundidade (<=0 = atras da camera)
    float project (V3 p, float& sx, float& sy) const
    {
        const V3 d = p - camPos;
        const float zc = dot (d, fwd);
        if (zc < 0.05f) return -1.0f;
        sx = std::round (W * 0.5f + focal * dot (d, right) / zc);
        sy = std::round (H * 0.5f - focal * dot (d, up) / zc);
        return zc;
    }
    bool visible (int x, int y, float depth) const
    {
        if (x < 0 || y < 0 || x >= W || y >= H) return false;
        return depth <= z[(size_t) (y * W + x)] + 0.05f;
    }

    // emissive = sem luz (neon). center = ponto "dentro" da peca para orientar as normais
    void draw (const Mesh& m, const Xform& xf, u32 base, bool emissive = false, V3 center = { 1e9f, 0, 0 }, u32 (*shader)(V3 n, u32 base) = nullptr)
    {
        std::vector<V3> wv (m.v.size());
        for (size_t i = 0; i < m.v.size(); ++i) wv[i] = xf.apply (m.v[i]);
        const V3 c = center.x > 1e8f ? xf.t : center;
        for (const auto& tri : m.f)
        {
            const V3 a = wv[(size_t) tri[0]], b = wv[(size_t) tri[1]], cc = wv[(size_t) tri[2]];
            V3 n = norm (cross (b - a, cc - a));
            const V3 mid = (a + b + cc) * (1.0f / 3.0f);
            if (dot (n, mid - c) < 0) n = n * -1.0f;
            if (dot (n, mid - camPos) > 0.0f) continue;   // de costas para a camera

            u32 fc = shader ? shader (n, base) : base;
            float r = (float) R (fc), g = (float) G (fc), bl = (float) B (fc);
            if (! emissive)
            {
                const float k = 0.42f + 0.7f * std::fmax (0.0f, dot (n, light));
                r *= k; g *= k; bl *= k;
            }
            const float depth = dot (mid - camPos, fwd);
            const float ft = std::fmin (1.0f, std::fmax (0.0f, (depth - fogNear) / (fogFar - fogNear)));
            r += (R (fogColor) - r) * ft; g += (G (fogColor) - g) * ft; bl += (B (fogColor) - bl) * ft;
            fillTri (a, b, cc, r, g, bl);
        }
    }

private:
    void fillTri (V3 a, V3 b, V3 c, float r, float g, float bl)
    {
        float ax, ay, bx, by, cx, cy;
        const float za = project (a, ax, ay), zb = project (b, bx, by), zc = project (c, cx, cy);
        if (za <= 0 || zb <= 0 || zc <= 0) return;
        const float area = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax);
        if (std::fabs (area) < 1e-6f) return;
        const int x0 = std::max (0, (int) std::floor (std::fmin (ax, std::fmin (bx, cx))));
        const int x1 = std::min (W - 1, (int) std::ceil (std::fmax (ax, std::fmax (bx, cx))));
        const int y0 = std::max (0, (int) std::floor (std::fmin (ay, std::fmin (by, cy))));
        const int y1 = std::min (H - 1, (int) std::ceil (std::fmax (ay, std::fmax (by, cy))));
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x)
            {
                const float px = (float) x + 0.5f, py = (float) y + 0.5f;
                float w0 = (bx - px) * (cy - py) - (by - py) * (cx - px);
                float w1 = (cx - px) * (ay - py) - (cy - py) * (ax - px);
                float w2 = (ax - px) * (by - py) - (ay - py) * (bx - px);
                if (area < 0) { w0 = -w0; w1 = -w1; w2 = -w2; }
                if (w0 < 0 || w1 < 0 || w2 < 0) continue;
                const float s = w0 + w1 + w2;
                const float d = (w0 * za + w1 * zb + w2 * zc) / s;
                const size_t i = (size_t) (y * W + x);
                if (d < z[i])
                {
                    z[i] = d;
                    col[i * 3] = r; col[i * 3 + 1] = g; col[i * 3 + 2] = bl;
                }
            }
    }
};

} // namespace amu::px
