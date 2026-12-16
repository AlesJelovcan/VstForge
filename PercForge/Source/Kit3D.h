#pragma once
// The kit in 3D: a drum kit model (Wavefront OBJ, e.g. exported from Blender) drawn by a small software renderer
// (z-buffer, smooth shading, 2x anti-aliasing), so it needs no GPU and works in every host. Its pieces are matched
// to pads by their names (Kick, Snare, Tom1.., HiHat / HiHatBottom, Crash1.., Ride, China, Splash; "Stand" = still)
// and move on every hit, by how hard it was played: heads flex, drums shake, cymbals wobble and ring down, the
// hi-hat opens and closes. Click a piece to play it, drag to turn the kit, wheel to zoom, double-click to reset.
// Message thread only. A model is loaded from text, so it can come from the plugin itself or from a user file.

#include <juce_gui_basics/juce_gui_basics.h>
#include "DrumEngine.h"
#include <cmath>
#include <vector>
#include <array>

namespace kit3d
{
struct V3
{
    float x = 0, y = 0, z = 0;
    V3 operator+ (V3 o) const { return { x + o.x, y + o.y, z + o.z }; }
    V3 operator- (V3 o) const { return { x - o.x, y - o.y, z - o.z }; }
    V3 operator* (float s) const { return { x * s, y * s, z * s }; }
    float dot (V3 o) const { return x * o.x + y * o.y + z * o.z; }
    V3 cross (V3 o) const { return { y * o.z - z * o.y, z * o.x - x * o.z, x * o.y - y * o.x }; }
    float len() const { return std::sqrt (dot (*this)); }
    V3 norm() const { const float l = len(); return l > 1e-9f ? *this * (1.0f / l) : V3 { 0, 1, 0 }; }
};
// rotation of p around an axis through the origin (Rodrigues)
inline V3 rotate (V3 p, V3 axis, float angle)
{
    const float c = std::cos (angle), s = std::sin (angle);
    return p * c + axis.cross (p) * s + axis * (axis.dot (p) * (1.0f - c));
}

enum Role { Static, Kick, Snare, Tom, HatTop, HatBottom, Crash, Ride, China, Splash };
enum Surface { Shell, Head, FrontHead, Metal, Chrome, Hardware };

struct Model
{
    struct Corner { int v, n; };
    struct Tri { Corner c[3]; int obj; Surface surf; };
    struct Object
    {
        juce::String name;
        Role role = Static;
        int index = 0;                 // Tom 1, 2, 3...; Crash 1, 2...
        V3 lo { 1e9f, 1e9f, 1e9f }, hi { -1e9f, -1e9f, -1e9f }, centre;
        V3 axis { 0, 1, 0 };           // drums: the shell's axis; cymbals: up
        float radius = 0.1f;           // drums: head radius; cymbals: half the width
        std::vector<int> verts;        // every vertex of the object
        std::vector<int> headVerts;    // drums: the vertices of their heads
    };
    std::vector<V3> pos, normals;
    std::vector<Tri> tris;
    std::vector<Object> objects;
    V3 lo { 1e9f, 1e9f, 1e9f }, hi { -1e9f, -1e9f, -1e9f };
    bool ok() const { return ! tris.empty(); }
};

inline Role roleFromName (const juce::String& n, int& index)
{
    const auto s = n.toLowerCase();
    index = s.retainCharacters ("0123456789").getIntValue();
    if (s.contains ("stand") || s.contains ("pedal") || s.contains ("throne") || s.contains ("mount")) return Static;
    if (s.contains ("hat") && (s.contains ("bottom") || s.contains ("lower"))) return HatBottom;   // before "tom": bot-tom
    if (s.contains ("hat")) return HatTop;
    if (s.contains ("kick") || s.contains ("bass")) return Kick;
    if (s.contains ("snare")) return Snare;
    if (s.contains ("tom")) return Tom;
    if (s.contains ("ride")) return Ride;
    if (s.contains ("china")) return China;
    if (s.contains ("splash")) return Splash;
    if (s.contains ("crash") || s.contains ("cymbal")) return Crash;
    return Static;
}

inline Surface surfaceFor (Role role, const juce::String& objName, const juce::String& material)
{
    const auto m = material.toLowerCase();
    if (role == Crash || role == Ride || role == China || role == Splash || role == HatTop || role == HatBottom) return Metal;
    if (objName.toLowerCase().contains ("stand") || role == Static) return Chrome;
    if (m.startsWith ("skin") || m.contains ("head")) return role == Kick && m.contains ("-") ? FrontHead : Head;
    if (m == "material" || m.contains ("hoop") || m.contains ("rim") || m.contains ("chrome")) return Hardware;
    return Shell;
}

// Wavefront OBJ: v, vn, f (polygons are fanned into triangles), o / g, usemtl
inline Model loadObj (const juce::String& text)
{
    Model m;
    juce::String objName = "object", material;
    int cur = -1;
    auto startObject = [&] (const juce::String& name)
    {
        Model::Object o;
        o.name = name;
        int idx = 0;
        o.role = roleFromName (name, idx);
        o.index = idx;
        m.objects.push_back (o);
        cur = (int) m.objects.size() - 1;
    };
    for (auto line : juce::StringArray::fromLines (text))
    {
        line = line.trim();
        if (line.startsWith ("v "))
        {
            const auto t = juce::StringArray::fromTokens (line.substring (2), " ", "");
            if (t.size() >= 3) m.pos.push_back ({ t[0].getFloatValue(), t[1].getFloatValue(), t[2].getFloatValue() });
        }
        else if (line.startsWith ("vn "))
        {
            const auto t = juce::StringArray::fromTokens (line.substring (3), " ", "");
            if (t.size() >= 3) m.normals.push_back (V3 { t[0].getFloatValue(), t[1].getFloatValue(), t[2].getFloatValue() }.norm());
        }
        else if (line.startsWith ("o ") || line.startsWith ("g "))
        {
            objName = line.substring (2).trim();
            startObject (objName);
        }
        else if (line.startsWith ("usemtl "))
            material = line.substring (7).trim();
        else if (line.startsWith ("f "))
        {
            if (cur < 0) startObject (objName);
            const auto t = juce::StringArray::fromTokens (line.substring (2), " ", "");
            std::vector<Model::Corner> cs;
            for (const auto& tok : t)
            {
                const auto parts = juce::StringArray::fromTokens (tok, "/", "");
                int vi = parts[0].getIntValue(), ni = parts.size() > 2 ? parts[2].getIntValue() : 0;
                if (vi < 0) vi = (int) m.pos.size() + vi + 1;
                if (ni < 0) ni = (int) m.normals.size() + ni + 1;
                if (vi > 0 && vi <= (int) m.pos.size()) cs.push_back ({ vi - 1, ni > 0 && ni <= (int) m.normals.size() ? ni - 1 : -1 });
            }
            const auto surf = surfaceFor (m.objects[(size_t) cur].role, m.objects[(size_t) cur].name, material);
            for (size_t k = 2; k < cs.size(); ++k)
                m.tris.push_back ({ { cs[0], cs[k - 1], cs[k] }, cur, surf });
        }
    }
    // per object: its vertices, bounds, the head vertices and the drum's axis
    std::vector<int> owner (m.pos.size(), -1);
    std::vector<char> isHead (m.pos.size(), 0);
    std::vector<V3> headNormalSum (m.objects.size());
    for (const auto& t : m.tris)
        for (const auto& c : t.c)
        {
            if (owner[(size_t) c.v] < 0) owner[(size_t) c.v] = t.obj;
            if (t.surf == Head || t.surf == FrontHead) isHead[(size_t) c.v] = 1;
        }
    for (const auto& t : m.tris)
        if (t.surf == Head || t.surf == FrontHead)
        {
            auto n = (m.pos[(size_t) t.c[1].v] - m.pos[(size_t) t.c[0].v]).cross (m.pos[(size_t) t.c[2].v] - m.pos[(size_t) t.c[0].v]);
            auto& sum = headNormalSum[(size_t) t.obj];
            if (sum.dot (n) < 0) n = n * -1.0f;   // both heads of a drum point along the same axis
            sum = sum + n;
        }
    for (size_t i = 0; i < m.pos.size(); ++i)
    {
        const auto& p = m.pos[i];
        m.lo = { std::min (m.lo.x, p.x), std::min (m.lo.y, p.y), std::min (m.lo.z, p.z) };
        m.hi = { std::max (m.hi.x, p.x), std::max (m.hi.y, p.y), std::max (m.hi.z, p.z) };
        if (owner[i] < 0) continue;
        auto& o = m.objects[(size_t) owner[i]];
        o.verts.push_back ((int) i);
        if (isHead[i]) o.headVerts.push_back ((int) i);
        o.lo = { std::min (o.lo.x, p.x), std::min (o.lo.y, p.y), std::min (o.lo.z, p.z) };
        o.hi = { std::max (o.hi.x, p.x), std::max (o.hi.y, p.y), std::max (o.hi.z, p.z) };
    }
    for (size_t k = 0; k < m.objects.size(); ++k)
    {
        auto& o = m.objects[k];
        o.centre = (o.lo + o.hi) * 0.5f;
        if (headNormalSum[k].len() > 1e-9f) o.axis = headNormalSum[k].norm();
        float r = 0.0f;
        for (int v : o.headVerts.empty() ? o.verts : o.headVerts)
        {
            const auto d = m.pos[(size_t) v] - o.centre;
            r = std::max (r, (d - o.axis * d.dot (o.axis)).len());
        }
        o.radius = std::max (0.01f, r);
    }
    return m;
}

// Which pad plays which piece (pad numbers as in Sounds.h / KitView.h)
inline std::vector<int> padsFor (const Model::Object& o)
{
    switch (o.role)
    {
        case Kick:      return { 0, 29 };
        case Snare:     return { 1, 2, 3 };
        case Tom:       return o.index <= 1 ? std::vector<int> { 7, 16 } : o.index == 2 ? std::vector<int> { 8, 17 }
                                                                                       : std::vector<int> { 9, 18, 30, 31 };
        case HatTop:    return { 4, 6, 19, 20 };
        case HatBottom: return { 4, 6, 19, 20 };
        case Ride:      return { 12, 13, 23 };
        case China:     return { 14, 26 };
        case Splash:    return { 15, 25 };
        case Crash:     return o.index <= 1 ? std::vector<int> { 10, 21, 15, 25 } : std::vector<int> { 11, 22, 24, 14, 26 };
        case Static:    break;
    }
    return {};
}
} // namespace kit3d

namespace kit3d
{
// One frame's input (copied from the view, so the renderer can run on its own thread) and output
struct Anim { float amp = 0.0f, t = 0.0f, tiltDir = 0.0f, glow = 0.0f; };
struct FrameIn
{
    int width = 1, height = 1;
    float azimuth = 2.79f, elevation = 0.75f, distance = 1.0f, hatOpen = 0.0f;
    std::vector<Anim> anim;
};
struct Cam
{
    V3 eye, fwd, right, up;
    float focal = 1.0f, cx = 0, cy = 0;
    V3 toView (V3 p) const { const auto d = p - eye; return { d.dot (right), d.dot (up), d.dot (fwd) }; }
};
struct P2 { float x, y, z; };
struct FrameOut
{
    juce::Image image;
    std::vector<int> idbuf;          // which object is in each (supersampled) pixel: for clicks
    std::vector<P2> proj;            // every vertex on screen (supersampled pixels)
    std::vector<V3> posNow;          // every vertex this frame
    int w = 0, h = 0, ss = 2;
};

class Renderer
{
public:
    void render (const Model& model, const FrameIn& in, FrameOut& out)
    {
        constexpr int ss = 2;   // 2x2 samples per pixel: smooth edges (the downsampling below assumes 2)
        const int w = std::max (1, in.width * ss), h = std::max (1, in.height * ss);
        if (! out.image.isValid() || out.image.getWidth() != in.width || out.image.getHeight() != in.height)
            out.image = juce::Image (juce::Image::RGB, std::max (1, in.width), std::max (1, in.height), false);
        out.w = w; out.h = h; out.ss = ss;
        zbuf.assign ((size_t) w * (size_t) h, 1e30f);
        out.idbuf.assign ((size_t) w * (size_t) h, -1);
        if (bg.size() != (size_t) w * (size_t) h * 3)
        {
            bg.resize ((size_t) w * (size_t) h * 3);
            for (int y = 0; y < h; ++y)
            {
                const float t = (float) y / (float) h;
                for (int x = 0; x < w; ++x)
                {
                    const float dx = ((float) x / (float) w - 0.5f), vign = 1.0f - 0.6f * dx * dx;
                    auto* p = &bg[((size_t) y * (size_t) w + (size_t) x) * 3];
                    p[0] = (0.03f + 0.04f * (1.0f - t)) * vign; p[1] = (0.03f + 0.035f * (1.0f - t)) * vign; p[2] = (0.04f + 0.05f * (1.0f - t)) * vign;
                }
            }
        }
        rgb = bg;
        animate (model, in, out.posNow);
        const Cam cam = camera (model, in, w, h);
        auto& proj = out.proj;
        const auto& posNow = out.posNow;
        proj.resize (posNow.size());
        for (size_t i = 0; i < posNow.size(); ++i)
        {
            const auto v = cam.toView (posNow[i]);
            proj[i] = { cam.cx + cam.focal * v.x / std::max (1e-4f, v.z), cam.cy - cam.focal * v.y / std::max (1e-4f, v.z), v.z };
        }
        const V3 lightDir = V3 { -0.4f, 0.9f, 0.5f }.norm(), fill = V3 { 0.6f, 0.3f, -0.4f }.norm();
        for (const auto& t : model.tris)
        {
            const auto& A = proj[(size_t) t.c[0].v]; const auto& B = proj[(size_t) t.c[1].v]; const auto& C = proj[(size_t) t.c[2].v];
            if (A.z < 0.05f || B.z < 0.05f || C.z < 0.05f) continue;
            const float area = (B.x - A.x) * (C.y - A.y) - (B.y - A.y) * (C.x - A.x);
            if (std::abs (area) < 1e-6f) continue;
            const int minX = std::max (0, (int) std::floor (std::min ({ A.x, B.x, C.x })));
            const int maxX = std::min (w - 1, (int) std::ceil (std::max ({ A.x, B.x, C.x })));
            const int minY = std::max (0, (int) std::floor (std::min ({ A.y, B.y, C.y })));
            const int maxY = std::min (h - 1, (int) std::ceil (std::max ({ A.y, B.y, C.y })));
            if (minX > maxX || minY > maxY) continue;
            // shading at each corner (two lights + a glint), interpolated across the triangle
            float cr = 0.5f, cg = 0.5f, cb = 0.5f, spec = 0.0f;
            surfaceColour (t.surf, cr, cg, cb, spec);
            const auto& an = in.anim[(size_t) t.obj];
            const float glow = an.glow * (t.surf == Metal ? 0.55f : t.surf == Head ? 0.25f : 0.12f);
            const V3 faceN = (posNow[(size_t) t.c[1].v] - posNow[(size_t) t.c[0].v]).cross (posNow[(size_t) t.c[2].v] - posNow[(size_t) t.c[0].v]).norm();
            float shade[3][3];
            for (int k = 0; k < 3; ++k)
            {
                const auto& cn = t.c[k];
                V3 n = (cn.n >= 0 && ! moved[(size_t) cn.v]) ? model.normals[(size_t) cn.n] : faceN;
                const V3 p = posNow[(size_t) cn.v];
                const V3 toEye = (cam.eye - p).norm();
                if (n.dot (toEye) < 0) n = n * -1.0f;   // two-sided
                const float dif = std::max (0.0f, n.dot (lightDir)) * 0.85f + std::max (0.0f, n.dot (fill)) * 0.25f + 0.16f;
                const V3 hv = (lightDir + toEye).norm();
                const float c1 = std::max (0.0f, n.dot (hv)), c8 = (c1 * c1) * (c1 * c1) * (c1 * c1) * (c1 * c1);
                const float sp = spec * (t.surf == Metal ? c8 * c8 * c8 : c8 * c8 * c8 * c8 * c8 * c8);
                shade[k][0] = cr * dif + sp + glow; shade[k][1] = cg * dif + sp + glow * 0.85f; shade[k][2] = cb * dif + sp + glow * 0.6f;
            }
            const float inv = 1.0f / area;
            // barycentric weights step by a constant per pixel
            const float w0dx = -(C.y - B.y) * inv, w1dx = -(A.y - C.y) * inv;
            const float w0dy = (C.x - B.x) * inv, w1dy = (A.x - C.x) * inv;
            const float px0 = (float) minX + 0.5f, py0 = (float) minY + 0.5f;
            float w0row = ((B.x - px0) * (C.y - py0) - (B.y - py0) * (C.x - px0)) * inv;
            float w1row = ((C.x - px0) * (A.y - py0) - (C.y - py0) * (A.x - px0)) * inv;
            const int obj = t.obj;
            for (int y = minY; y <= maxY; ++y, w0row += w0dy, w1row += w1dy)
            {
                float w0 = w0row, w1 = w1row;
                size_t idx = (size_t) y * (size_t) w + (size_t) minX;
                for (int x = minX; x <= maxX; ++x, w0 += w0dx, w1 += w1dx, ++idx)
                {
                    const float w2 = 1.0f - w0 - w1;
                    if (w0 < 0 || w1 < 0 || w2 < 0) continue;
                    const float z = w0 * A.z + w1 * B.z + w2 * C.z;
                    if (z >= zbuf[idx]) continue;
                    zbuf[idx] = z;
                    out.idbuf[idx] = obj;
                    auto* p = &rgb[idx * 3];
                    p[0] = w0 * shade[0][0] + w1 * shade[1][0] + w2 * shade[2][0];
                    p[1] = w0 * shade[0][1] + w1 * shade[1][1] + w2 * shade[2][1];
                    p[2] = w0 * shade[0][2] + w1 * shade[1][2] + w2 * shade[2][2];
                }
            }
        }
        // down to the window size: average each 2x2, gentle tone curve (a lookup table: this runs every frame)
        if (toneLut.empty())
        {
            toneLut.resize (4096);
            for (int i = 0; i < 4096; ++i)
            {
                const float v = (float) i / 4095.0f * 2.0f;
                toneLut[(size_t) i] = (juce::uint8) juce::jlimit (0, 255, (int) (255.0f * std::sqrt (v / (1.0f + v * 0.35f))));
            }
        }
        auto tone = [this] (float v) { return toneLut[(size_t) juce::jlimit (0, 4095, (int) (v * 0.25f * 0.5f * 4095.0f))]; };
        juce::Image::BitmapData bd (out.image, juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < out.image.getHeight(); ++y)
        {
            auto* line = bd.getLinePointer (y);
            const float* r0 = &rgb[((size_t) (y * ss)) * (size_t) w * 3];
            const float* r1 = r0 + (size_t) w * 3;
            for (int x = 0; x < out.image.getWidth(); ++x)
            {
                const float* a = r0 + (size_t) x * 6; const float* b = r1 + (size_t) x * 6;
                auto* px = reinterpret_cast<juce::PixelRGB*> (line + x * bd.pixelStride);
                px->setARGB (255, tone (a[0] + a[3] + b[0] + b[3]), tone (a[1] + a[4] + b[1] + b[4]), tone (a[2] + a[5] + b[2] + b[5]));
            }
        }
    }

private:
    void animate (const Model& model, const FrameIn& in, std::vector<V3>& posNow)
    {
        const auto& anim = in.anim;
        const float hatOpen = in.hatOpen;
        posNow = model.pos;
        moved.assign (model.pos.size(), 0);
        V3 hatLift { 0, 0, 0 };
        for (size_t k = 0; k < model.objects.size(); ++k)
        {
            const auto& o = model.objects[k];
            const auto& a = anim[k];
            if (o.role == HatTop)
                hatLift = V3 { 0, 1, 0 } * (0.05f * (model.hi.y - model.lo.y) * hatOpen);
            const float decay = a.amp * std::exp (-a.t * (o.role == Kick || o.role == Snare || o.role == Tom ? 9.0f : 1.6f));
            if (decay < 0.002f && o.role != HatTop) continue;
            if (o.role == Kick || o.role == Snare || o.role == Tom)
            {
                // the heads flex like a membrane (deepest in the middle), the drum shakes a little
                const float flex = decay * std::cos (a.t * 2.0f * juce::MathConstants<float>::pi * 3.5f) * o.radius * 0.15f;
                const float shake = decay * std::sin (a.t * 2.0f * juce::MathConstants<float>::pi * 5.0f) * o.radius * 0.025f;
                for (int v : o.verts) posNow[(size_t) v] = posNow[(size_t) v] - o.axis * shake;   // a shift keeps the normals
                for (int v : o.headVerts)
                {
                    const auto d = model.pos[(size_t) v] - o.centre;
                    const float along = d.dot (o.axis);
                    const float r = (d - o.axis * along).len() / o.radius;
                    const float inward = along >= 0.0f ? -1.0f : 1.0f;
                    posNow[(size_t) v] = posNow[(size_t) v] + o.axis * (inward * flex * std::max (0.0f, 1.0f - r * r));
                    moved[(size_t) v] = 1;
                }
            }
            else if (o.role != Static)
            {
                // cymbals tilt and wobble around their middle, the tilt direction slowly turning
                const float tilt = decay * 0.16f * std::cos (a.t * 2.0f * juce::MathConstants<float>::pi * 1.4f);
                const float dir = a.tiltDir + a.t * 2.0f * juce::MathConstants<float>::pi * 0.9f;
                const V3 axis = V3 { std::cos (dir), 0.0f, std::sin (dir) };
                const V3 pivot = o.centre;
                for (int v : o.verts)
                {
                    posNow[(size_t) v] = pivot + rotate (model.pos[(size_t) v] - pivot, axis, tilt);
                    moved[(size_t) v] = 1;
                }
            }
        }
        // the top hi-hat cymbal lifts as the pedal opens
        for (const auto& o : model.objects)
            if (o.role == HatTop)
                for (int v : o.verts) posNow[(size_t) v] = posNow[(size_t) v] + hatLift;
    }


    static Cam camera (const Model& model, const FrameIn& in, int w, int h)
    {
        const V3 centre = (model.lo + model.hi) * 0.5f;
        const float size = (model.hi - model.lo).len();
        Cam c;
        // the kit's front faces +z (the drummer sits at -z): azimuth 0 = from the front
        const V3 dir { std::sin (in.azimuth) * std::cos (in.elevation), std::sin (in.elevation), std::cos (in.azimuth) * std::cos (in.elevation) };
        c.eye = centre + dir * (size * 1.2f * in.distance);
        c.fwd = (centre - c.eye).norm();
        c.right = c.fwd.cross ({ 0, 1, 0 }).norm();
        c.up = c.right.cross (c.fwd);
        c.focal = (float) std::min (w, h) * 1.75f;
        c.cx = (float) w * 0.5f; c.cy = (float) h * 0.5f;
        return c;
    }

    // the colour of a surface (linear 0..1), and how shiny it is
    static void surfaceColour (Surface s, float& r, float& g, float& b, float& spec)
    {
        switch (s)
        {
            case Shell:     r = 0.42f; g = 0.07f; b = 0.10f; spec = 0.35f; break;   // wine red lacquer
            case Head:      r = 0.88f; g = 0.86f; b = 0.80f; spec = 0.10f; break;   // coated white head
            case FrontHead: r = 0.08f; g = 0.08f; b = 0.09f; spec = 0.30f; break;   // black front head
            case Metal:     r = 0.62f; g = 0.43f; b = 0.15f; spec = 0.70f; break;   // cymbal bronze
            case Chrome:    r = 0.62f; g = 0.64f; b = 0.68f; spec = 0.90f; break;
            case Hardware:  r = 0.70f; g = 0.72f; b = 0.75f; spec = 0.90f; break;
        }
    }

    std::vector<char> moved;
    std::vector<float> zbuf, rgb, bg;
    std::vector<juce::uint8> toneLut;
};
} // namespace kit3d

class DrumKit3DView : public juce::Component, private juce::Thread
{
    using V3 = kit3d::V3;

public:
    std::function<void (int pad, float velocity01)> onHit;
    std::function<juce::String (int pad)> padName;   // for the hover text
    std::function<void()> onMenu;                     // right-click

    DrumKit3DView() : juce::Thread ("PercForge 3D kit") {}
    ~DrumKit3DView() override
    {
        signalThreadShouldExit();
        wake.signal();
        stopThread (2000);
    }

    void setModel (kit3d::Model m)
    {
        stopThread (2000);
        model = std::move (m);
        anim.assign (model.objects.size(), {});
        front = {}; back = {};
        resetCamera();
        if (model.ok())
            startThread (juce::Thread::Priority::low);
        requestFrame();
    }
    bool hasModel() const { return model.ok(); }

    // a pad was played (velocity 0..1)
    void hit (int pad, float velocity)
    {
        for (size_t k = 0; k < model.objects.size(); ++k)
        {
            const auto pads = kit3d::padsFor (model.objects[k]);
            if (std::find (pads.begin(), pads.end(), pad) == pads.end()) continue;
            auto& a = anim[k];
            if (pad == 21 || pad == 22) { a.amp *= 0.15f; continue; }   // crash chokes
            a.amp = std::min (1.6f, a.amp * 0.5f + 0.35f + velocity);
            a.t = 0.0f;
            a.tiltDir = rng.nextFloat() * juce::MathConstants<float>::twoPi;
            a.glow = 1.0f;
            const auto role = model.objects[k].role;
            if (role == kit3d::HatTop || role == kit3d::HatBottom)
                hatOpenTarget = pad == 6 ? 1.0f : pad == 19 ? 0.45f : 0.0f;
            if (pad == 5) { hatOpenTarget = 0.0f; a.amp *= 0.3f; }
        }
        animating = true;
    }
    // MIDI CC4 hi-hat pedal (0 = open .. 1 = closed), when the song sends it
    void setHatPedal (float closed01)
    {
        if (std::abs (closed01 - lastPedal) > 0.01f) { lastPedal = closed01; hatOpenTarget = 1.0f - closed01; animating = true; }
    }

    // 30 Hz from the editor's timer: moves the animation on, asks for a new frame, shows finished ones
    void tick()
    {
        if (! model.ok()) return;
        const float dt = 1.0f / 30.0f;
        bool any = std::abs (hatOpen - hatOpenTarget) > 0.002f;
        hatOpen += (hatOpenTarget - hatOpen) * 0.45f;
        for (auto& a : anim)
        {
            if (a.amp <= 0.002f && a.glow <= 0.01f) { a.amp = 0.0f; continue; }
            a.t += dt;
            a.glow *= 0.82f;
            any = true;
        }
        if (any || animating) { animating = any; requestFrame(); }
        if (frameReady.exchange (false)) repaint();
    }

    void paint (juce::Graphics& g) override
    {
        if (! model.ok())
        {
            g.setColour (juce::Colours::white.withAlpha (0.6f));
            g.drawFittedText ("No 3D kit model. Right-click: Load 3D kit model (.obj)", getLocalBounds(), juce::Justification::centred, 2);
            return;
        }
        {
            const juce::ScopedLock sl (swapLock);
            if (front.image.isValid())
                g.drawImage (front.image, getLocalBounds().toFloat());
        }
        g.setColour (juce::Colours::white.withAlpha (0.55f));
        g.setFont (juce::FontOptions (11.0f));
        g.drawText (hoverPad >= 0 ? hoverText : juce::String ("drag to turn, wheel to zoom, double-click to reset"),
                    8, 6, getWidth() - 16, 16, juce::Justification::centredLeft);
    }

    void resized() override { requestFrame(); }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu()) { if (onMenu) onMenu(); return; }
        dragStart = e.position;
        dragAz = azimuth; dragEl = elevation;
        dragged = false;
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu() || (e.getDistanceFromDragStart() < 4 && ! dragged)) return;
        dragged = true;
        azimuth = dragAz - (e.position.x - dragStart.x) * 0.01f;
        elevation = juce::jlimit (-0.2f, 1.45f, dragEl + (e.position.y - dragStart.y) * 0.01f);
        requestFrame();
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (dragged || e.mods.isPopupMenu()) return;
        int pad = -1; float vel = 0.8f;
        pick (e.position, pad, vel);
        if (pad >= 0 && onHit) onHit (pad, vel);
    }
    void mouseMove (const juce::MouseEvent& e) override
    {
        int pad = -1; float vel = 0.0f;
        pick (e.position, pad, vel);
        if (pad != hoverPad)
        {
            hoverPad = pad;
            hoverText = pad >= 0 ? (padName ? padName (pad) : juce::String (pad + 1)) : juce::String();
            repaint();
        }
    }
    void mouseExit (const juce::MouseEvent&) override { if (hoverPad >= 0) { hoverPad = -1; repaint(); } }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
    {
        distance = juce::jlimit (0.45f, 3.0f, distance * (w.deltaY > 0 ? 0.92f : 1.08f));
        requestFrame();
    }
    void mouseDoubleClick (const juce::MouseEvent&) override { resetView(); }
    void resetView() { resetCamera(); requestFrame(); }

    // the drummer's view: from behind the kit, a little to the left, from above
    void resetCamera() { azimuth = 2.79f; elevation = 0.75f; distance = 1.0f; }

    // renders one frame now, on this thread (for tests and screenshots)
    void renderNow()
    {
        kit3d::FrameIn in;
        fillInput (in);
        renderer.render (model, in, back);
        const juce::ScopedLock sl (swapLock);
        std::swap (front, back);
    }

private:
    void fillInput (kit3d::FrameIn& in) const
    {
        in.width = std::max (1, getWidth()); in.height = std::max (1, getHeight());
        in.azimuth = azimuth; in.elevation = elevation; in.distance = distance; in.hatOpen = hatOpen;
        in.anim = anim;
    }
    void requestFrame()
    {
        if (! model.ok() || getWidth() <= 0) return;
        {
            const juce::ScopedLock sl (inputLock);
            fillInput (pending);
            havePending = true;
        }
        wake.signal();
    }
    // the render thread: draws the latest requested frame, then swaps it in for paint() and clicks
    void run() override
    {
        while (! threadShouldExit())
        {
            wake.wait (200);
            kit3d::FrameIn in;
            {
                const juce::ScopedLock sl (inputLock);
                if (! havePending) continue;
                in = pending;
                havePending = false;
            }
            renderer.render (model, in, back);
            {
                const juce::ScopedLock sl (swapLock);
                std::swap (front, back);
            }
            frameReady = true;
        }
    }

    // which pad is under the mouse: the piece, then where on it (rim / edge / bell / middle)
    void pick (juce::Point<float> at, int& pad, float& vel)
    {
        pad = -1;
        const juce::ScopedLock sl (swapLock);
        const int x = (int) (at.x * (float) front.ss), y = (int) (at.y * (float) front.ss);
        if (x < 0 || y < 0 || x >= front.w || y >= front.h || front.idbuf.empty()) return;
        const int obj = front.idbuf[(size_t) y * (size_t) front.w + (size_t) x];
        if (obj < 0) return;
        const auto& o = model.objects[(size_t) obj];
        const auto pads = kit3d::padsFor (o);
        if (pads.empty()) return;
        // the point on the piece: the nearest vertex on screen gives how far from the middle it is
        float best = 1e30f; V3 p = o.centre;
        for (int v : o.verts)
        {
            const auto& q = front.proj[(size_t) v];
            const float d = (q.x - (float) x) * (q.x - (float) x) + (q.y - (float) y) * (q.y - (float) y);
            if (d < best) { best = d; p = front.posNow[(size_t) v]; }
        }
        const auto d = p - o.centre;
        const float r = (d - o.axis * d.dot (o.axis)).len() / o.radius;
        vel = juce::jlimit (0.35f, 1.0f, 1.05f - 0.45f * r);
        pad = pads[0];
        if ((o.role == kit3d::Snare || o.role == kit3d::Tom) && r > 0.88f && pads.size() > 1) pad = pads[1];
        if (o.role == kit3d::Ride) pad = r < 0.25f ? 13 : r > 0.85f ? 23 : 12;
        if (o.role == kit3d::HatTop || o.role == kit3d::HatBottom) pad = r > 0.8f ? 6 : 4;
    }

    kit3d::Model model;
    std::vector<kit3d::Anim> anim;
    kit3d::Renderer renderer;
    kit3d::FrameOut front, back;
    kit3d::FrameIn pending;
    bool havePending = false;
    juce::CriticalSection inputLock, swapLock;
    juce::WaitableEvent wake;
    std::atomic<bool> frameReady { false };
    float azimuth = 2.79f, elevation = 0.75f, distance = 1.0f;
    float dragAz = 0, dragEl = 0;
    juce::Point<float> dragStart;
    bool dragged = false, animating = false;
    float hatOpen = 0.0f, hatOpenTarget = 0.0f, lastPedal = -1.0f;
    int hoverPad = -1;
    juce::String hoverText;
    juce::Random rng { 7 };
};
