#pragma once
// A drummer who plays what PercForge plays, drawn into the 3D kit (Kit3D.h). Plain C++, no JUCE; UI thread only.
// The kit view tells it where each pad is hit (setTarget) and when a pad sounds (strike); update() poses the figure
// for a moment in time and rebuilds its mesh (a few thousand triangles of capsules and boxes).
// Hits are only known when they sound, so every stroke lands at the hit itself: the stick is down on the head at
// the strike and rebounds up to a height set by the velocity, where it waits for the next one.
// Hands: the snare and the pieces on the drummer's left take the left hand, the hi-hat (crossed), the ride and the
// pieces on the right the right hand, the toms the hand that is free; a hand that has just played gives the next
// hit to the other one. Feet: the kick pedal (right), the hi-hat pedal (left: down for closed, up for open), and a
// second kick pedal the left foot moves over to while the left kick (pad 29) plays.
// Sizes are in metres times U, the kit's units per metre, found from the bass drum (22", radius 0.28 m) and the
// snare's height.

#include <array>
#include <cmath>
#include "Kit3D.h"

namespace perc3d
{
class Drummer
{
public:
    enum Limb { None, RightHand, LeftHand, EitherHand, RightFoot, HatFoot, LeftKick };
    static constexpr int kPads = 32;

    // finds the seat, the pedals and the scale from the kit's snare, kick and hi-hat
    void place (const Mesh& kit)
    {
        const int snare = find (kit, "snare"), kick = find (kit, "kick");
        const int hat = find (kit, "hihat") >= 0 ? find (kit, "hihat") : find (kit, "hihatstand");
        floorY = kit.lo.y;
        const V3 mid = (kit.lo + kit.hi) * 0.5f;
        V3 snareTop = snare >= 0 ? kit.objs[(size_t) snare].playDisk (false).centre : V3 { mid.x, floorY + 1.2f, kit.lo.z };
        if (kick >= 0)
        {
            const auto& k = kit.objs[(size_t) kick];
            U = 0.5f * std::max (k.hi.x - k.lo.x, k.hi.y - k.lo.y) / 0.28f;
            kickCentre = (k.lo + k.hi) * 0.5f;
            batterZ = k.lo.z;
        }
        else
        {
            U = snare >= 0 ? 0.5f * (kit.objs[(size_t) snare].hi.x - kit.objs[(size_t) snare].lo.x) / 0.18f
                           : len (kit.hi - kit.lo) / 2.6f;
            kickCentre = { snareTop.x, floorY + 0.28f * U, snareTop.z + 0.5f * U };
            batterZ = kickCentre.z - 0.2f * U;
        }
        if (snare < 0) snareTop = { kickCentre.x, floorY + 0.62f * U, batterZ - 0.35f * U };
        // a snare head sits about 0.62 m up: when the model's kit is lower than its bass drum suggests, the drummer
        // takes the smaller size, so they fit the stools and the stands rather than towering over them
        if (snare >= 0) U = std::min (U, (snareTop.y - floorY) / 0.62f);
        const float seatY = std::clamp (snareTop.y - 0.17f * U, floorY + 0.40f * U, floorY + 0.56f * U);
        seat = { kickCentre.x, seatY, std::min (snareTop.z - 0.36f * U, batterZ - 0.62f * U) };
        // pedals: heel points (the foot runs toward +z)
        kickHeel = { kickCentre.x - 0.06f * U, floorY + 0.03f * U, batterZ - 0.33f * U };
        kick2Heel = { kickCentre.x + 0.13f * U, floorY + 0.03f * U, batterZ - 0.33f * U };
        if (hat >= 0)
        {
            const auto& h = kit.objs[(size_t) hat];
            const V3 c = (h.lo + h.hi) * 0.5f;
            hatHeel = { c.x - 0.04f * U, floorY + 0.03f * U, std::min (c.z - 0.30f * U, seat.z + 0.42f * U) };
        }
        else
            hatHeel = { seat.x + 0.30f * U, floorY + 0.03f * U, seat.z + 0.45f * U };
        homeR = snareTop + V3 { 0.10f * U, 0.0f, 0.0f } * -1.0f;
        homeL = snareTop + V3 { 0.03f * U, 0.0f, -0.02f * U };
        for (auto& h : hands) { h.from = h.contact = &h == &hands[0] ? homeR : homeL; }
        torsoLean = { 0, 0, 0 };
        placed = true;
        buildMaterials();
    }

    float units() const { return U; }
    V3 seatPoint() const { return seat; }
    void setHome (Limb hand, V3 p) { (hand == LeftHand ? homeL : homeR) = p; hands[hand == LeftHand ? 1 : 0].contact = p; hands[hand == LeftHand ? 1 : 0].from = p; }

    // the side of the drummer a point is on: which hand plays it
    Limb handFor (V3 p) const
    {
        const float r = dot (p - seat, right());
        return r > 0.22f * U ? RightHand : r < -0.30f * U ? LeftHand : EitherHand;
    }

    // Where the sticks land on one piece of the kit, for its pads (the kinds and pads of KitView.h's kPieces).
    enum PieceKind { Drum, Snare, Kick, Cymbal, Ride, Hat, Other };
    void aim (const Object& o, PieceKind kind, int pad, int pad2 = -1, int pad3 = -1)
    {
        const Disk d = o.playDisk (kind == Kick);
        if (kind == Kick) { setTarget (pad, d.centre, RightFoot); return; }
        V3 n = d.normal.y < 0 ? d.normal * -1.0f : d.normal;
        if (len (n) < 0.5f) n = up();
        V3 toward = seat - d.centre;
        toward = toward - n * dot (toward, n);
        toward = len (toward) < 1e-4f ? n * 0.0f + V3 { 0, 0, -1 } : norm (toward);
        const bool metal = kind == Cymbal || kind == Ride || kind == Hat;
        const float r = metal ? 0.5f * std::max (o.hi.x - o.lo.x, o.hi.z - o.lo.z) : d.radius;
        auto at = [&] (float f) { return d.centre + toward * (f * r) + n * (0.012f * U); };
        switch (kind)
        {
            case Snare:
                setTarget (pad, at (0.15f), LeftHand);
                setTarget (pad2, at (0.92f), LeftHand);
                setTarget (pad3, at (0.55f), LeftHand);
                setHome (LeftHand, at (0.2f));
                break;
            case Drum:
                setTarget (pad, at (0.2f), handFor (d.centre));
                setTarget (pad2, at (0.92f), handFor (d.centre));
                break;
            case Hat:
                setTarget (pad, at (0.55f), RightHand, true, 1.0f);
                setTarget (pad2, at (0.6f), RightHand, true, 0.5f);
                setTarget (pad3, at (0.85f), RightHand, true, 0.0f);
                setHome (RightHand, at (0.55f));
                break;
            case Ride:
                setTarget (pad, at (0.55f), handFor (d.centre));
                setTarget (pad2, at (0.12f), handFor (d.centre));
                setTarget (pad3, at (0.92f), handFor (d.centre));
                break;
            case Cymbal:
                setTarget (pad, at (0.85f), handFor (d.centre));
                setTarget (pad2, at (0.85f), handFor (d.centre));
                setTarget (pad3, at (0.85f), handFor (d.centre));
                break;
            case Kick:
            case Other:
                setTarget (pad, at (0.0f), handFor (d.centre));
                break;
        }
    }

    // the pedal pads, which have no part of their own in the model
    void aimFeet (int hatPedal, int footSplash, int leftKickPad)
    {
        setTarget (hatPedal, {}, HatFoot);
        setTarget (footSplash, {}, HatFoot);
        setTarget (leftKickPad, {}, LeftKick);
    }

    void setTarget (int pad, V3 point, Limb limb, bool hatClosure = false, float closure = 0.0f)
    {
        if (pad < 0 || pad >= kPads) return;
        targets[(size_t) pad] = { point, limb, hatClosure, closure };
    }
    void clearTargets() { targets = {}; }

    void strike (int pad, float velocity, double now)
    {
        if (pad < 0 || pad >= kPads || ! placed) return;
        const auto& t = targets[(size_t) pad];
        const float v = std::clamp (velocity, 0.05f, 1.0f);
        lastEvent = now;
        if (t.setsHat) hatClosed = t.closure;
        switch (t.limb)
        {
            case None: return;
            case RightFoot: rightFoot = { now, v }; nod = { now, 0.5f * v }; return;
            case LeftKick:  leftKick = { now, v }; usedLeftKick = true; return;
            case HatFoot:   hatChick = { now, v }; hatClosed = 1.0f; return;
            case RightHand: case LeftHand: case EitherHand: break;
        }
        auto busy = [&] (const Hand& h) { return now - h.lastHit < (h.lastPad == pad ? 0.045 : 0.07); };
        int which = t.limb == LeftHand ? 1 : 0;
        if (t.limb == EitherHand)
            which = hands[0].lastHit <= hands[1].lastHit ? 0 : 1;
        if (busy (hands[(size_t) which]) && ! busy (hands[(size_t) (1 - which)]))
            which = 1 - which;
        auto& h = hands[(size_t) which];
        h.contact = t.point;
        h.from = t.point;
        h.lastHit = now;
        h.lastPad = pad;
        h.vel = v;
        if (v > 0.75f) nod = { now, 0.35f * v };
    }

    // the hi-hat pedal from MIDI CC4 (0 up/open .. 1 down/closed); only a change moves the foot
    void setHatPedal (float v)
    {
        if (std::abs (v - lastCc) > 0.01f) { hatClosed = v; lastCc = v; }
    }

    // poses the figure at time `now` (seconds) and rebuilds the mesh; false once it has settled (nothing to redraw)
    bool update (double now)
    {
        if (! placed) return false;
        const double since = now - lastEvent;
        const bool moving = since < 3.5 || ! posed || std::abs (hatFootAngle - hatTargetAngle()) > 0.003f;
        if (! moving) return false;
        const float dt = posed ? (float) std::clamp (now - lastUpdate, 0.0, 0.1) : 1.0f;
        lastUpdate = now;
        pose (now, dt);
        build();
        posed = true;
        return true;
    }

    const Mesh& mesh() const { return m; }

    // the tip of a hand's stick and the foot angle of the kick pedal, for tests
    V3 stickTip (int hand) const { return tips[(size_t) hand]; }
    float stickReach (int hand) const { return len (P.tip[(size_t) hand] - P.hand[(size_t) hand]) / U; }   // metres
    V3 targetOf (int pad) const { return targets[(size_t) pad].point; }
    float kickPedalAngle() const { return kickAngle; }
    float hatPedalAngle() const { return hatFootAngle; }

private:
    struct Target { V3 point; Limb limb = None; bool setsHat = false; float closure = 0.0f; };
    struct Hand { V3 contact, from; double lastHit = -100.0; int lastPad = -1; float vel = 0.6f; };
    struct Event { double t = -100.0; float vel = 0.0f; };

    std::array<Target, kPads> targets {};
    std::array<Hand, 2> hands {};   // 0 right, 1 left
    Event rightFoot, leftKick, hatChick, nod;
    bool usedLeftKick = false, placed = false, posed = false;
    float hatClosed = 1.0f, lastCc = -1.0f;
    double lastEvent = -100.0, lastUpdate = 0.0;

    float U = 3.0f, floorY = -1.0f, batterZ = 0.0f;
    V3 seat, kickCentre, kickHeel, kick2Heel, hatHeel, homeR, homeL;
    V3 torsoLean;
    float kickAngle = 0.4f, kick2Angle = 0.4f, hatFootAngle = 0.1f, leftOnKick = 0.0f;
    std::array<V3, 2> tips {};
    Mesh m;
    enum Mat { Skin, Shirt, Jeans, Shoe, Hair, Stick, Metal, Chrome, Felt, Seat, NumMats };

    static V3 up() { return { 0, 1, 0 }; }
    static V3 fwd() { return { 0, 0, 1 }; }
    static V3 right() { return { -1, 0, 0 }; }   // the drummer faces +z, so their right hand is at -x
    static constexpr float kPi = 3.14159265f;
    static float deg (float d) { return d * kPi / 180.0f; }

    static int find (const Mesh& kit, const char* name)
    {
        for (size_t i = 0; i < kit.objs.size(); ++i)
        {
            std::string n;
            for (char c : kit.objs[i].name)
            {
                if (c == '.' || c == '_') break;
                n += (char) std::tolower ((unsigned char) c);
            }
            if (n == name) return (int) i;
        }
        return -1;
    }

    // rotates v toward `towards` (any vector not along v) by angle a
    static V3 tilt (V3 v, V3 towards, float a)
    {
        const V3 p = norm (towards - v * dot (towards, v));
        return v * std::cos (a) + p * std::sin (a);
    }
    static float ease (double t, float tau) { return t <= 0 ? 0.0f : 1.0f - std::exp (-(float) t / tau); }

    // ------------------------------------------------------------------ pose
    struct Pose
    {
        V3 pelvis, chest, neck, head, shoulder[2], elbow[2], hand[2], tip[2];
        V3 hip[2], knee[2], ankle[2], toe[2];
        V3 headFwd;
    } P;

    float hatTargetAngle() const { return deg (3.0f + 20.0f * (1.0f - hatClosed)); }

    void pose (double now, float dt)
    {
        const float a = 0.29f * U, b = 0.27f * U, stick = 0.41f * U;
        auto smooth = [&] (float tau) { return 1.0f - std::exp (-dt / tau); };

        // the feet: pedal angle up from the floor (heel down), 3 degrees = pressed
        auto pedal = [&] (const Event& k, float restDeg)
        {
            const double t = now - k.t;
            const float up = deg (3.0f) + (deg (restDeg + 8.0f * k.vel) - deg (3.0f)) * ease (t - 0.01, 0.07f);
            return t < 0.6 ? up : deg (restDeg);
        };
        kickAngle = pedal (rightFoot, 22.0f);
        kick2Angle = pedal (leftKick, 22.0f);
        const float lk = now - leftKick.t < 1.4 ? 1.0f : 0.0f;
        leftOnKick += (lk - leftOnKick) * smooth (lk > leftOnKick ? 0.04f : 0.35f);
        {
            float target = hatTargetAngle();
            const double t = now - hatChick.t;
            if (t < 0.4) target = deg (3.0f) + (target - deg (3.0f)) * ease (t - 0.01, 0.06f);
            hatFootAngle += (target - hatFootAngle) * smooth (0.03f);
        }

        // where each hand's stick is: down on the target at a hit, then up and waiting
        V3 handAt[2], tipAt[2];
        for (int i = 0; i < 2; ++i)
        {
            auto& h = hands[(size_t) i];
            const double t = now - h.lastHit;
            const V3 home = i == 0 ? homeR : homeL;
            if (t > 1.6) h.contact = h.from + (home - h.from) * ease (t - 1.6, 0.45f);
            const float ready = deg (18.0f + 42.0f * h.vel), rest = deg (22.0f);
            float lift = ready * ease (t, 0.045f);
            if (t > 0.35) lift = rest + (ready - rest) * std::exp (-(float) (t - 0.35) / 0.3f);
            const V3 sh = seat + V3 { (i == 0 ? -1.0f : 1.0f) * 0.19f * U, 0.50f * U, 0.0f };
            V3 flat = h.contact - sh;
            flat.y = 0;
            flat = len (flat) < 1e-4f ? fwd() : norm (flat);
            // at the hit the stick points away from the drummer and a little down
            const V3 dc = tilt (flat, up() * -1.0f, deg (12.0f));
            const V3 handC = h.contact - dc * stick;
            const V3 dir = tilt (dc, up(), lift);
            handAt[i] = handC + up() * (0.10f * U * lift) - flat * (0.03f * U * lift);
            tipAt[i] = handAt[i] + dir * stick;
        }

        // the torso leans and turns toward far targets (smoothed, so it sways rather than jumps)
        V3 lean { 0, 0, 0 };
        for (int i = 0; i < 2; ++i)
        {
            const V3 sh = seat + V3 { (i == 0 ? -1.0f : 1.0f) * 0.19f * U, 0.50f * U, 0.0f };
            const V3 d = handAt[i] - sh;
            const float over = len (d) - 0.86f * (a + b);
            if (over > 0) lean = lean + norm ({ d.x, 0.0f, d.z }) * over;
        }
        const float lmax = 0.36f * U;
        if (len (lean) > lmax) lean = norm (lean) * lmax;
        lean = lean + fwd() * (0.07f * U);   // sitting up, a little forward
        torsoLean = torsoLean + (lean - torsoLean) * smooth (len (lean) > len (torsoLean) ? 0.03f : 0.2f);

        // body
        const float nodNow = nod.vel * std::exp (-(float) std::max (0.0, now - nod.t) / 0.09f);
        P.pelvis = seat + up() * (0.10f * U);
        const V3 spine = norm (up() * (0.50f * U) + torsoLean + fwd() * (nodNow * 0.03f * U));
        P.chest = P.pelvis + spine * (0.44f * U);
        const V3 across = norm (cross (spine, fwd()) * -1.0f);   // toward the drummer's left
        const V3 sideL = norm (right() * -1.0f - spine * dot (right() * -1.0f, spine));
        (void) across;
        for (int i = 0; i < 2; ++i)
            P.shoulder[i] = P.chest + sideL * ((i == 0 ? -1.0f : 1.0f) * 0.19f * U) - spine * (0.03f * U);
        P.neck = P.chest + spine * (0.07f * U);
        P.headFwd = norm (tilt (fwd(), up() * -1.0f, deg (14.0f) + nodNow * 0.5f));
        P.head = P.neck + spine * (0.11f * U) + P.headFwd * (0.02f * U);

        // arms: two bones, elbows out and down
        for (int i = 0; i < 2; ++i)
        {
            V3 hnd = handAt[i];
            V3 d = hnd - P.shoulder[i];
            // a shoulder reaches out a little toward a far target
            P.shoulder[i] = P.shoulder[i] + norm (d) * std::clamp (len (d) - 0.9f * (a + b), 0.0f, 0.07f * U);
            const V3 s = P.shoulder[i];
            d = hnd - s;
            float dl = len (d);
            const float reach = 0.995f * (a + b);
            if (dl > reach) { hnd = s + d * (reach / dl); dl = reach; d = hnd - s; }
            dl = std::max (dl, std::abs (a - b) + 0.01f * U);
            const V3 ax = norm (d);
            const float along = (a * a - b * b + dl * dl) / (2.0f * dl);
            const float hgt = std::sqrt (std::max (0.0f, a * a - along * along));
            const V3 pole0 = norm (sideL * (i == 0 ? -1.0f : 1.0f) + up() * -0.9f + fwd() * -0.2f);
            const V3 pole = norm (pole0 - ax * dot (pole0, ax));
            P.elbow[i] = s + ax * along + pole * hgt;
            P.hand[i] = hnd;
            // an arm that falls a little short still lands the stick (it slides in the hand, up to 15 %)
            const V3 st = tipAt[i] - hnd;
            P.tip[i] = len (st) <= 1.15f * stick ? tipAt[i] : hnd + norm (st) * (1.15f * stick);
            tips[(size_t) i] = P.tip[i];
        }

        // legs: hips to the pedals, knees up and a little out
        const V3 leftHeel = hatHeel + (kick2Heel - hatHeel) * leftOnKick;
        const float leftAngle = hatFootAngle + (kick2Angle - hatFootAngle) * leftOnKick;
        const V3 heels[2] { kickHeel, leftHeel };
        const float angles[2] { kickAngle, leftAngle };
        const float th = 0.43f * U, sn = 0.42f * U, foot = 0.25f * U;
        for (int i = 0; i < 2; ++i)
        {
            P.hip[i] = P.pelvis + V3 { (i == 0 ? -1.0f : 1.0f) * 0.10f * U, -0.04f * U, 0.02f * U };
            const V3 fdir = tilt (fwd(), up(), angles[i]);
            P.ankle[i] = heels[i] + up() * (0.07f * U) + fwd() * (0.03f * U);
            P.toe[i] = heels[i] + fdir * foot + up() * (0.03f * U);
            V3 d = P.ankle[i] - P.hip[i];
            float dl = std::min (len (d), 0.995f * (th + sn));
            const V3 ax = norm (d);
            const float along = (th * th - sn * sn + dl * dl) / (2.0f * dl);
            const float hgt = std::sqrt (std::max (0.0f, th * th - along * along));
            const V3 pole0 = norm (up() + fwd() * 0.6f + right() * (i == 0 ? 0.25f : -0.25f));
            const V3 pole = norm (pole0 - ax * dot (pole0, ax));
            P.knee[i] = P.hip[i] + ax * along + pole * hgt;
        }
    }

    // ------------------------------------------------------------------ mesh
    void buildMaterials()
    {
        m.mats.clear();
        auto add = [&] (const char* n, V3 kd, Material::Look look, float ks = 0.0f)
        {
            Material mt;
            mt.name = n; mt.kd = kd; mt.ks = { ks, ks, ks }; mt.ns = 50; mt.look = look;
            m.mats.push_back (mt);
        };
        add ("skin", { 0.62f, 0.36f, 0.24f }, Material::Head);
        add ("shirt", { 0.035f, 0.035f, 0.04f }, Material::Head);
        add ("jeans", { 0.05f, 0.075f, 0.13f }, Material::Head);
        add ("shoe", { 0.02f, 0.02f, 0.02f }, Material::Hardware);
        add ("hair", { 0.035f, 0.022f, 0.014f }, Material::Head);
        add ("stick", { 0.72f, 0.50f, 0.26f }, Material::Painted, 0.25f);
        add ("pedal", { 0.18f, 0.18f, 0.2f }, Material::Hardware);
        add ("chrome", { 0.8f, 0.8f, 0.8f }, Material::Chrome);
        add ("felt", { 0.85f, 0.85f, 0.82f }, Material::Head);
        add ("seat", { 0.03f, 0.03f, 0.03f }, Material::Hardware);
    }

    void addVertex (V3 p, V3 n) { m.pos.push_back (p); m.nrm.push_back (norm (n)); }
    void addTri (int a, int b, int c, int mat)
    {
        Tri t;
        t.v[0] = t.n[0] = a; t.v[1] = t.n[1] = b; t.v[2] = t.n[2] = c;
        t.mat = mat; t.obj = 0;
        m.tris.push_back (t);
    }

    // a capsule from a (radius ra) to b (radius rb): a tapered tube with round ends; a == b makes a sphere
    void capsule (V3 a, V3 b, float ra, float rb, int mat, int sides = 10)
    {
        V3 ax = b - a;
        const float l = len (ax);
        ax = l > 1e-6f ? ax * (1.0f / l) : up();
        const V3 u = norm (std::abs (ax.y) < 0.9f ? cross (ax, up()) : cross (ax, fwd()));
        const V3 w = cross (ax, u);
        constexpr int capRings = 3;
        const int first = (int) m.pos.size();
        addVertex (a - ax * ra, ax * -1.0f);
        int rings = 0;
        auto ring = [&] (V3 c, float r, float slope)
        {
            for (int s = 0; s < sides; ++s)
            {
                const float ang = 2.0f * kPi * (float) s / (float) sides;
                const V3 radial = u * std::cos (ang) + w * std::sin (ang);
                addVertex (c + radial * r, radial * std::cos (slope) + ax * std::sin (slope));
            }
            ++rings;
        };
        for (int k = capRings - 1; k >= 0; --k)   // the cap at a, from near the pole to the equator
        {
            const float ph = -0.5f * kPi * (float) k / (float) capRings;
            ring (a + ax * (ra * std::sin (ph)), ra * std::cos (ph), ph);
        }
        for (int k = 0; k < capRings; ++k)        // the cap at b
        {
            const float ph = 0.5f * kPi * (float) k / (float) capRings;
            ring (b + ax * (rb * std::sin (ph)), rb * std::cos (ph), ph);
        }
        addVertex (b + ax * rb, ax);
        const int last = (int) m.pos.size() - 1;
        auto at = [&] (int r, int s) { return first + 1 + r * sides + (s % sides); };
        for (int s = 0; s < sides; ++s)
        {
            addTri (first, at (0, s), at (0, s + 1), mat);
            addTri (last, at (rings - 1, s + 1), at (rings - 1, s), mat);
        }
        for (int r = 0; r + 1 < rings; ++r)
            for (int s = 0; s < sides; ++s)
            {
                addTri (at (r, s), at (r + 1, s), at (r + 1, s + 1), mat);
                addTri (at (r, s), at (r + 1, s + 1), at (r, s + 1), mat);
            }
    }

    // a box around c with half-axes x, y, z
    void box (V3 c, V3 x, V3 y, V3 z, int mat)
    {
        const V3 ax[3] { x, y, z };
        for (int f = 0; f < 3; ++f)
            for (float sgn : { -1.0f, 1.0f })
            {
                const V3 n = ax[f] * sgn, e1 = ax[(f + 1) % 3], e2 = ax[(f + 2) % 3];
                const int base = (int) m.pos.size();
                const V3 o = c + n;
                addVertex (o - e1 - e2, n); addVertex (o + e1 - e2, n); addVertex (o + e1 + e2, n); addVertex (o - e1 + e2, n);
                addTri (base, base + 1, base + 2, mat);
                addTri (base, base + 2, base + 3, mat);
            }
    }

    // a pedal: footboard from the heel at angle `ang`, and a beater swinging into the bass drum head
    void kickPedal (V3 heel, float ang, bool beater)
    {
        const V3 d = tilt (fwd(), up(), ang);
        const float L = 0.27f * U;
        const V3 side = right() * (0.045f * U);
        box (heel + up() * (0.008f * U) + fwd() * (L * 0.5f), side, up() * (0.008f * U), fwd() * (L * 0.5f), Metal);   // base plate
        box (heel + d * (L * 0.5f) + up() * (0.022f * U), side * 0.9f, up() * (0.008f * U), d * (L * 0.48f), Metal);    // footboard
        if (! beater) return;
        // the beater pivots above the front of the pedal; it is upright (on the head) when the pedal is down
        const V3 pivot { heel.x, floorY + 0.15f * U, batterZ - 0.07f * U };
        const float rod = std::clamp (kickCentre.y - pivot.y, 0.10f * U, 0.30f * U);
        const float touch = std::asin (std::clamp (0.07f * U / rod, 0.0f, 0.9f));
        const float swing = touch - (ang - deg (3.0f)) * 2.2f;
        const V3 head = pivot + tilt (up(), fwd(), swing) * rod;
        box ({ pivot.x, (pivot.y + floorY) * 0.5f, pivot.z }, right() * (0.07f * U), up() * ((pivot.y - floorY) * 0.5f), fwd() * (0.012f * U), Metal);
        capsule (pivot, head, 0.006f * U, 0.006f * U, Chrome, 6);
        capsule (head + right() * (0.025f * U), head - right() * (0.025f * U), 0.025f * U, 0.025f * U, Felt, 8);
    }

    void build()
    {
        m.pos.clear(); m.nrm.clear(); m.tris.clear();
        // throne
        const V3 seatTop = seat + up() * (0.02f * U);
        capsule (seatTop - up() * (0.03f * U), seatTop, 0.17f * U, 0.17f * U, Seat, 16);
        capsule ({ seat.x, floorY + 0.02f * U, seat.z }, seatTop - up() * (0.03f * U), 0.02f * U, 0.02f * U, Chrome, 8);
        for (int i = 0; i < 3; ++i)
        {
            const float ang = 2.0f * kPi * (float) i / 3.0f + 0.5f;
            capsule ({ seat.x, floorY + 0.12f * U, seat.z },
                     { seat.x + std::cos (ang) * 0.24f * U, floorY + 0.01f * U, seat.z + std::sin (ang) * 0.24f * U },
                     0.012f * U, 0.012f * U, Chrome, 6);
        }
        // pedals
        kickPedal (kickHeel, kickAngle, true);
        if (usedLeftKick) kickPedal (kick2Heel, kick2Angle, true);
        {
            const V3 d = tilt (fwd(), up(), hatFootAngle);
            box (hatHeel + d * (0.14f * U) + up() * (0.02f * U), right() * (0.04f * U), up() * (0.008f * U), d * (0.14f * U), Metal);
        }

        // legs
        for (int i = 0; i < 2; ++i)
        {
            capsule (P.hip[i], P.knee[i], 0.085f * U, 0.065f * U, Jeans);
            capsule (P.knee[i], P.ankle[i], 0.06f * U, 0.045f * U, Jeans);
            capsule (P.ankle[i] - fwd() * (0.04f * U), P.toe[i], 0.045f * U, 0.04f * U, Shoe);
        }
        // body
        capsule (P.hip[0], P.hip[1], 0.10f * U, 0.10f * U, Jeans);
        capsule (P.pelvis + up() * (0.02f * U), P.chest - (P.chest - P.pelvis) * 0.12f, 0.15f * U, 0.17f * U, Shirt, 12);
        capsule (P.shoulder[0], P.shoulder[1], 0.065f * U, 0.065f * U, Shirt);
        capsule (P.chest, P.neck + (P.head - P.neck) * 0.3f, 0.045f * U, 0.045f * U, Skin);
        capsule (P.head, P.head + up() * (0.001f * U), 0.105f * U, 0.105f * U, Skin, 12);
        capsule (P.head + up() * (0.02f * U) - P.headFwd * (0.025f * U), P.head + up() * (0.021f * U) - P.headFwd * (0.025f * U),
                 0.107f * U, 0.107f * U, Hair, 12);
        // arms and sticks
        for (int i = 0; i < 2; ++i)
        {
            capsule (P.shoulder[i], P.elbow[i], 0.055f * U, 0.045f * U, Shirt);
            capsule (P.elbow[i], P.hand[i], 0.04f * U, 0.032f * U, Skin);
            capsule (P.hand[i], P.hand[i] + up() * (0.001f * U), 0.042f * U, 0.042f * U, Skin, 8);
            const V3 dir = norm (P.tip[i] - P.hand[i]);
            capsule (P.hand[i] - dir * (0.06f * U), P.tip[i], 0.0085f * U, 0.006f * U, Stick, 6);
        }
    }
};
} // namespace perc3d
