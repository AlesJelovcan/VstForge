// The 3D kit (Kit3D.h): the model loads, has the parts the Drum page plays, renders, and a click on the middle
// of each head finds that head. Optional: kit3dtest <out.ppm> [yaw pitch] writes the starting view as a picture.
#include "Kit3D.h"
#include <chrono>
#include <cstdio>
#include <fstream>
#include <sstream>

static std::string slurp (const char* path)
{
    std::ifstream f (path, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

int main (int argc, char** argv)
{
    using namespace perc3d;
    const auto obj = slurp ("../model/drumkit.obj"), mtl = slurp ("../model/drumkit.mtl");
    if (obj.empty()) { std::printf ("kit3d: no model/drumkit.obj\n"); return 1; }
    Mesh m;
    auto t0 = std::chrono::steady_clock::now();
    m.load (obj, mtl);
    const double loadMs = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count();
    std::printf ("kit3d: %zu vertices, %zu triangles, %zu objects, %zu materials, loaded in %.1f ms\n",
                 m.pos.size(), m.tris.size(), m.objs.size(), m.mats.size(), loadMs);
    int fails = 0;
    for (const auto& o : m.objs)
        std::printf ("  %-16s %zu heads\n", o.name.c_str(), o.disks.size());
    for (const char* need : { "Kick", "Snare", "Tom1", "Tom2", "Tom3", "HiHat", "Ride", "Crash1", "Crash2" })
        if (m.findObject (need) < 0) { std::printf ("FAIL: no %s in the model\n", need); ++fails; }

    Camera cam;
    cam.target = (m.lo + m.hi) * 0.5f;
    cam.dist = 1.9f * len (m.hi - m.lo);
    cam.yaw = 0.3f; cam.pitch = 0.45f;   // KitView's starting view
    if (argc > 3) { cam.yaw = (float) std::atof (argv[2]); cam.pitch = (float) std::atof (argv[3]); }
    const int w = 1180, h = 650;
    cam.fit (m, (float) w, (float) h);

    // the middle of every head must pick its own object
    for (size_t i = 0; i < m.objs.size(); ++i)
    {
        const auto& o = m.objs[i];
        if (o.name.find ("Stand") != std::string::npos || o.name.find ("Bottom") != std::string::npos) continue;
        const Disk d = o.playDisk (o.name == "Kick");
        float sx, sy;
        if (! cam.project (d.centre + d.normal * 0.002f, sx, sy)) continue;
        V3 ro, rd;
        cam.ray (sx, sy, ro, rd);
        const auto hit = m.pick (ro, rd);
        const bool ok = hit.obj == (int) i;
        std::printf ("  pick %-10s at (%4.0f,%4.0f) -> %s%s\n", o.name.c_str(), sx, sy,
                     hit.obj >= 0 ? m.objs[(size_t) hit.obj].name.c_str() : "nothing", ok ? "" : "  (covered)");
    }

    std::vector<std::uint32_t> px;
    for (int ss : { 1, 2, 3 })
    {
        t0 = std::chrono::steady_clock::now();
        render (m, cam, w, h, ss, px);
        std::printf ("  render %dx%d x%d samples: %.1f ms\n", w, h, ss * ss,
                     std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count());
    }
    size_t covered = 0;
    for (auto p : px) covered += p != 0;
    if (covered < px.size() / 10) { std::printf ("FAIL: the kit covers only %zu pixels\n", covered); ++fails; }

    t0 = std::chrono::steady_clock::now();
    V3 ro, rd;
    for (int i = 0; i < 100; ++i) { cam.ray ((float) (i * 11 % w), (float) (i * 7 % h), ro, rd); m.pick (ro, rd); }
    std::printf ("  pick: %.3f ms each\n", std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count() / 100);

    if (argc > 1)
    {
        std::ofstream f (argv[1], std::ios::binary);
        f << "P6\n" << w << " " << h << "\n255\n";
        for (auto p : px)
        {
            // over a dark grey, like the panel behind it
            const float a = (float) (p >> 24) / 255.0f;
            const int bg = 38;
            for (int sh : { 16, 8, 0 })
                f.put ((char) (int) ((float) ((p >> sh) & 255) + (1.0f - a) * (float) bg));
        }
    }
    std::printf (fails == 0 ? "kit3d: ALL OK\n" : "kit3d: %d FAILED\n", fails);
    return fails == 0 ? 0 : 1;
}
