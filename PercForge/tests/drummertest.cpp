// The drummer (Drummer.h): plays a groove and a fill on the built-in kit. At every hit the stick tip must be on the
// piece it plays and the kick pedal down; the pose must stay finite and quick to build and draw.
// Optional: drummertest --frames <dir> [yaw pitch] writes 30 fps PPM frames of the kit with the drummer playing.
#include "Drummer.h"
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>

using namespace perc3d;

static std::string slurp (const char* path)
{
    std::ifstream f (path, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

// the pieces as in KitView.h's kPieces (object name, kind, pads)
struct Piece { const char* name; Drummer::PieceKind kind; int pad, pad2, pad3; };
static const Piece kPieces[] {
    { "Kick", Drummer::Kick, 0, -1, -1 }, { "Snare", Drummer::Snare, 1, 2, 3 }, { "Tom1", Drummer::Drum, 7, 16, -1 },
    { "Tom2", Drummer::Drum, 8, 17, -1 }, { "Tom3", Drummer::Drum, 9, 18, -1 }, { "HiHat", Drummer::Hat, 4, 19, 6 },
    { "Ride", Drummer::Ride, 12, 13, 23 }, { "Crash1", Drummer::Cymbal, 10, 21, -1 }, { "Crash2", Drummer::Cymbal, 11, 22, -1 },
};

struct Ev { double t; int pad; float vel; };

// two bars of groove (hats, kick, snare), a bar on the ride with double kicks, then a tom fill into a crash
static std::vector<Ev> groove()
{
    std::vector<Ev> e;
    const double beat = 60.0 / 110.0, s16 = beat / 4;
    double t = 0.3;
    for (int bar = 0; bar < 2; ++bar, t += 4 * beat)
        for (int i = 0; i < 16; ++i)
        {
            const double at = t + i * s16;
            if (i % 2 == 0) e.push_back ({ at, 4, i % 4 == 0 ? 0.9f : 0.6f });
            if (i == 0 || i == 8 || i == 10 || (bar == 1 && i == 7)) e.push_back ({ at, 0, 0.9f });
            if (i == 4 || i == 12) e.push_back ({ at, 1, 0.95f });
            if (bar == 1 && i == 14) e.push_back ({ at, 6, 0.8f });
        }
    for (int i = 0; i < 16; ++i)
    {
        const double at = t + i * s16;
        if (i % 2 == 0) e.push_back ({ at, i == 0 ? 13 : 12, 0.75f });
        if (i % 4 != 1) e.push_back ({ at, i < 8 ? 0 : 29, 0.85f });
        if (i == 4 || i == 12) e.push_back ({ at, 1, 0.95f });
    }
    t += 4 * beat;
    const int fill[] { 1, 1, 7, 7, 8, 8, 9, 9, 1, 7, 8, 9, 9, 9, 1, 1 };
    for (int i = 0; i < 16; ++i)
        e.push_back ({ t + i * s16, fill[i], 0.7f + 0.02f * (float) i });
    t += 4 * beat;
    e.push_back ({ t, 10, 1.0f });
    e.push_back ({ t, 0, 1.0f });
    e.push_back ({ t + 2 * beat, 11, 0.9f });
    e.push_back ({ t + 2 * beat, 1, 0.9f });
    e.push_back ({ t + 2 * beat, 0, 0.9f });
    std::stable_sort (e.begin(), e.end(), [] (const Ev& a, const Ev& b) { return a.t < b.t; });
    return e;
}

static bool finite (const Mesh& m)
{
    for (const auto& p : m.pos)
        if (! std::isfinite (p.x) || ! std::isfinite (p.y) || ! std::isfinite (p.z)) return false;
    return true;
}

int main (int argc, char** argv)
{
    const auto obj = slurp ("../model/drumkit.obj"), mtl = slurp ("../model/drumkit.mtl");
    if (obj.empty()) { std::printf ("drummer: no model/drumkit.obj\n"); return 1; }
    Mesh kit;
    kit.load (obj, mtl);

    Drummer dr;
    dr.place (kit);
    for (const auto& p : kPieces)
    {
        const int o = kit.findObject (p.name);
        if (o < 0) { std::printf ("drummer: the model has no %s\n", p.name); return 1; }
        dr.aim (kit.objs[(size_t) o], p.kind, p.pad, p.pad2, p.pad3);
    }
    dr.aimFeet (5, 20, 29);
    const float U = dr.units();
    std::printf ("drummer: %.2f kit units per metre, seat at (%.2f %.2f %.2f)\n", U, dr.seatPoint().x, dr.seatPoint().y, dr.seatPoint().z);

    // camera and kit picture, for the frames and the timing of a drawn frame
    const int w = 960, h = 600;
    Camera cam;
    cam.target = (kit.lo + kit.hi) * 0.5f;
    cam.dist = 1.9f * len (kit.hi - kit.lo);
    cam.yaw = argc > 4 ? (float) std::atof (argv[3]) : 0.3f;
    cam.pitch = argc > 4 ? (float) std::atof (argv[4]) : 0.45f;
    cam.fit (kit, (float) w, (float) h);
    std::vector<std::uint32_t> kitPx, drPx;
    std::vector<float> depth;
    render (kit, cam, w, h, 2, kitPx, &depth);

    const char* frames = argc > 2 && std::strcmp (argv[1], "--frames") == 0 ? argv[2] : nullptr;
    const auto ev = groove();
    const double fps = 30.0, end = ev.back().t + 1.5;
    size_t next = 0;
    int bad = 0, nframes = 0;
    float worst = 0.0f;
    double buildMs = 0, drawMs = 0;
    for (int f = 0; f / fps < end; ++f)
    {
        const double now = f / fps;
        // hits are seen on the frame after they sound, like the editor's timer
        bool hitNow = false;
        while (next < ev.size() && ev[next].t <= now)
        {
            dr.strike (ev[next].pad, ev[next].vel, now);
            ++next;
            hitNow = true;
        }
        auto t0 = std::chrono::steady_clock::now();
        const bool moved = dr.update (now);
        buildMs += std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count();
        if (! finite (dr.mesh())) { std::printf ("  not finite at %.2f s\n", now); return 1; }
        for (int hnd = 0; hnd < 2; ++hnd)
            if (dr.stickReach (hnd) > 0.41f * 1.25f) { ++bad; std::printf ("  hand %d: the stick slides %.0f cm out of the hand (%.2f s)\n", hnd, (dr.stickReach (hnd) - 0.41f) * 100, now); }
        if (hitNow)
        {
            // every hand hit of this frame: one of the tips is on it
            for (size_t k = next; k-- > 0 && ev[k].t > now - 1.0 / fps;)
            {
                const int pad = ev[k].pad;
                if (pad == 0) { if (dr.kickPedalAngle() > 0.1f) { ++bad; std::printf ("  kick pedal up at a hit (%.2f s)\n", now); } continue; }
                if (pad == 29 || pad == 5) continue;
                float best = 1e9f;
                for (int hnd = 0; hnd < 2; ++hnd)
                    best = std::min (best, len (dr.stickTip (hnd) - dr.targetOf (pad)) / U);
                worst = std::max (worst, best);
                if (best > 0.04f) { ++bad; std::printf ("  pad %d: stick %.0f cm away at %.2f s\n", pad, best * 100, now); }
            }
        }
        if (frames != nullptr || f == 40)
        {
            // only the drummer's box is drawn each frame, behind the kit where the kit is nearer
            float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
            for (const auto& p : dr.mesh().pos)
            {
                float sx, sy;
                if (! cam.project (p, sx, sy)) continue;
                x0 = std::min (x0, sx); y0 = std::min (y0, sy); x1 = std::max (x1, sx); y1 = std::max (y1, sy);
            }
            const int bx = std::max (0, (int) x0 - 2), by = std::max (0, (int) y0 - 2);
            const int bw = std::min (w, (int) x1 + 3) - bx, bh = std::min (h, (int) y1 + 3) - by;
            Camera c2 = cam;
            c2.cx -= (float) bx; c2.cy -= (float) by;
            const DepthMap dm { depth.data(), w, h, bx, by };
            t0 = std::chrono::steady_clock::now();
            if (bw > 0 && bh > 0) render (dr.mesh(), c2, bw, bh, 2, drPx, nullptr, &dm);
            drawMs = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count();
            if (frames != nullptr)
            {
                char name[512];
                std::snprintf (name, sizeof name, "%s/f%04d.ppm", frames, nframes++);
                std::ofstream o (name, std::ios::binary);
                o << "P6\n" << w << " " << h << "\n255\n";
                for (int y = 0; y < h; ++y)
                    for (int x = 0; x < w; ++x)
                    {
                        // backdrop, then the kit, then the drummer (premultiplied "over")
                        float r = 0.07f + 0.05f * (float) y / (float) h, g = 0.06f, b = 0.09f;
                        auto over = [&] (std::uint32_t v)
                        {
                            const float a = (float) (v >> 24) / 255.0f;
                            r = r * (1 - a) + (float) ((v >> 16) & 255) / 255.0f;
                            g = g * (1 - a) + (float) ((v >> 8) & 255) / 255.0f;
                            b = b * (1 - a) + (float) (v & 255) / 255.0f;
                        };
                        over (kitPx[(size_t) y * w + x]);
                        if (x >= bx && y >= by && x < bx + bw && y < by + bh) over (drPx[(size_t) (y - by) * bw + (x - bx)]);
                        const unsigned char c[3] { (unsigned char) std::min (255.0f, r * 255), (unsigned char) std::min (255.0f, g * 255),
                                                   (unsigned char) std::min (255.0f, b * 255) };
                        o.write ((const char*) c, 3);
                    }
            }
        }
        (void) moved;
    }
    const int nf = (int) (end * fps);
    std::printf ("  %zu hits, worst stick miss %.1f cm; %zu triangles; pose+mesh %.2f ms, drawn %.1f ms a frame\n",
                 ev.size(), worst * 100, dr.mesh().tris.size(), buildMs / nf, drawMs);
    // settles: nothing to redraw a few seconds after the last hit
    if (dr.update (end + 5.0)) { std::printf ("  still moving after the hits stopped\n"); ++bad; }
    std::printf ("drummer: %s\n", bad == 0 ? "ALL OK" : "FAILED");
    return bad == 0 ? 0 : 1;
}
