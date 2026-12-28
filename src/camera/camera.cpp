#include "core/scene.hpp"

namespace film {

View camera(float t) {
    t = std::clamp(t, 0.f, 30.f);
    const Pose hull = body(t);
    View v;
    v.tilt = 8.f - 2.4f*smooth(0.f, 29.f, t);
    v.exposure = 1.02f - .075f*smooth(10.f, 25.f, t);

    V mark{};                    // point in the ship's rest frame
    float sx, sy, depth;         // its screen position and optical depth in metres
    float yaw, pitch, bank;      // from broadside, above the ship, CCW on screen
    float followAxis = 1.f, followRoll = 1.f, shake = 0.f;

    if (t < 5.f) {
        // Aft quarter. Leave room behind the bells as the bow approaches the rim.
        const float u = t/5.f;
        const float push = mix(u, smooth(0.f, 1.f, u), .32f);
        v.fov = 37.f - 3.8f*push;
        depth = 630.f - 154.f*push;
        sx = -.274f + .053f*push;
        sy = -.154f + .033f*push;
        yaw = 48.f - 2.2f*push;
        pitch = 9.5f - .5f*push;
        bank = 4.f + 1.2f*push;
        v.hx = .286f + .088f*push;
        v.hy = .103f + .013f*push;
        v.radius = .211f + .037f*push;
        v.roll = -12.f + bank;
    } else if (t < 10.f) {
        // Pass the bells looking forward, rise outside the radiator tips, then
        // close the distance to the windows only after clearing the wings.
        const float u = (t-5.f)/5.f;
        const float sweep = smooth(0.f, 1.f, u);
        const float travel = mix(u, sweep, .36f);
        const float rise = std::sin(pi*u);
        mark = {-114.f + 215.f*travel, 2.f + 1.4f*rise, 2.f + 9.f*smooth(0.f, .4f, u)};
        v.fov = 46.f;
        depth = 53.f + 5.f*rise - 21.f*smooth(.54f, .98f, u);
        sx = -.072f + .08f*travel;
        sy = -.045f + .03f*rise;
        yaw = 55.f - 38.f*sweep;
        pitch = 12.f + 11.f*rise - 6.f*sweep;
        bank = 5.f - 7.f*sweep;
        v.hx = .455f + .96f*sweep;
        v.hy = .065f + .15f*rise - .14f*sweep;
        v.radius = .198f + .026f*u;
        v.roll = -11.f + bank;
    } else if (t < 15.f) {
        // Hold a nearly inertial horizon through the attitude corrections.
        const float u = (t-10.f)/5.f;
        const float drift = smooth(0.f, 1.f, u);
        followAxis = .32f;
        followRoll = .12f;
        v.fov = 38.5f;
        depth = 302.f - 19.f*u;
        sx = -.094f + .043f*u;
        sy = -.056f - .04f*std::sin(pi*u);
        yaw = 30.f - 5.5f*drift;
        pitch = 7.f + 3.f*drift;
        bank = 3.f - 8.f*drift;
        v.hx = .307f + .146f*drift;
        v.hy = .095f + .045f*drift;
        v.radius = .274f + .036f*u;
        v.roll = -9.f + bank;
        shake = .0021f*smooth(10.2f, 11.6f, t);
    } else if (t < 20.f) {
        // Keep both the foot and tip of the mast in shot before swinging down
        // the truss, with the near panels passing under the line of sight.
        const float u = (t-15.f)/5.f;
        const float pan = smooth(16.1f, 19.15f, t);
        mark = mix(V{48.f, 28.f, 6.f}, V{5.f, 3.f, 13.f}, pan) - X*(9.f*u);
        v.fov = 42.f;
        depth = 52.f + 4.f*pan - 5.f*u;
        sx = .06f - .1f*pan;
        sy = -.03f + .06f*pan;
        yaw = 27.f - 16.f*pan - 5.f*u;
        pitch = 1.f + 13.f*pan + 5.f*u;
        bank = -4.f + 8.f*pan;
        v.hx = .64f + .38f*pan + .14f*u;
        v.hy = -.035f + .29f*pan + .05f*u;
        v.radius = .266f + .031f*u;
        v.roll = -9.f + bank;
        shake = .0025f + .0017f*std::sin(pi*pan);
    } else {
        // Keep the five sections in one moving frame. Continue the same dolly
        // through 25 s, then let the debris cross the left limb into shadow.
        const float u = sat((t-20.f)/5.f);
        const float track = smooth(0.f, 1.f, u);
        const float w = sat((t-25.f)/4.f);
        const float retreat = smooth(0.f, 1.f, w);
        const float fall = smooth(25.55f, 28.85f, t);
        followAxis = .4f*(1.f-retreat);
        followRoll = .12f*(1.f-retreat);
        v.fov = 37.f;
        // Match the incoming speed in log distance, easing to rest at 29 s.
        const float range = 380.f + 550.f*u*(.35f + .65f*u);
        const float slope = 4.f*(550.f*1.65f/5.f)/930.f;
        depth = range*std::exp(6.1f*retreat + slope*w*(1.f-w)*(1.f-w));
        sx = -.117f - .094f*track + .24f*fall;
        sy = -.1f + .15f*track - .05f*fall;
        yaw = 15.f + 3.f*track + 10.f*retreat;
        pitch = 9.f - 4.3f*track + .5f*retreat;
        bank = -4.f + 2.5f*track + 2.f*retreat;
        v.hx = .348f - .082f*track - .266f*retreat;
        v.hy = .089f - .105f*track + .021f*retreat;
        v.radius = .318f + .058f*track + .041f*retreat;
        v.roll = -6.5f + bank;
        shake = .0022f*(1.f-smooth(20.f, 24.f, t));
    }

    const V x = norm(mix(X, hull.r.x, followAxis));
    const V z = norm(cross(x, mix(Y, hull.r.y, followRoll)));
    const Rot mount{x, cross(z, x), z};
    const Rot lens = mount * turn(Y, -rad(yaw)) * turn(X, -rad(pitch)) * turn(Z, -rad(bank));
    const float height = 2.f*depth*std::tan(.5f*rad(v.fov));
    v.up = lens.y;
    v.aim = hull*mark - height*(sx*lens.x + sy*lens.y);
    v.eye = v.aim + depth*lens.z;

    // Small angular vibration, shared by the foreground and the distant sky.
    const float dx = shake*(std::sin(17.f*t) + .34f*std::sin(39.f*t));
    const float dy = shake*(.8f*std::sin(21.f*t + .7f) + .31f*std::sin(33.f*t));
    v.aim -= height*(dx*lens.x + dy*lens.y);
    v.hx += dx;
    v.hy += dy;
    return v;
}

} // namespace film
