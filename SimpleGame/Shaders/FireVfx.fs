#version 330 core
in vec2 v_Local;
flat in vec4 v_Color;
flat in vec4 v_Shape;
uniform bool u_LinearScene;
out vec4 color;

float hash(vec2 p)
{
    return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}
float noise(vec2 p)
{
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(i), hash(i + vec2(1,0)), f.x),
               mix(hash(i + vec2(0,1)), hash(i + vec2(1,1)), f.x), f.y);
}

float segmentDistance(vec2 p, vec2 a, vec2 b)
{
    vec2 edge = b - a;
    float t = clamp(dot(p - a, edge) / max(dot(edge, edge), .00001), 0.0, 1.0);
    return length(p - a - edge * t);
}

float fissureDistance(vec2 p)
{
    float distance = 1.0;
    for (int i = 0; i < 6; ++i)
    {
        float seed = float(i) + v_Shape.w;
        float angle = float(i) * 1.0472 + (hash(vec2(seed, 2)) - .5) * .55;
        vec2 direction = vec2(sin(angle), cos(angle));
        vec2 side = vec2(direction.y, -direction.x);
        vec2 joint = direction * (.32 + hash(vec2(seed, 3)) * .16)
                     + side * (hash(vec2(seed, 5)) - .5) * .22;
        vec2 tip = direction * (.68 + hash(vec2(seed, 7)) * .24)
                   + side * (hash(vec2(seed, 11)) - .5) * .23;
        vec2 spur = joint + direction * .24 + side * (.17 + hash(vec2(seed, 13)) * .16);
        distance = min(distance, segmentDistance(p, vec2(0), joint));
        distance = min(distance, segmentDistance(p, joint, tip));
        distance = min(distance, segmentDistance(p, joint, spur));
    }
    return distance;
}

void main()
{
    vec2 p = v_Local;
    float phase = v_Shape.y;
    float radius = length(p);
    float angle = radius > .00001 ? atan(p.x, p.y) : 0.0;
    float mask = 0;
    float core = 0;
    int shape = int(v_Shape.x + 0.5);
    // Large boss telegraphs use inexpensive analytic masks instead of full-quad noise.
    float turbulence = (shape < 9 || shape == 13)
        ? noise(p * 8.0 + vec2(v_Shape.w, -phase * 8.0)) : 0.0;
    if (shape == 0)
    {
        // A pinched flame with upward-moving turbulence, soft edges and a hot heart.
        p.x += sin(p.y * 5.0 + phase * 9.0 + v_Shape.w) * .14 * (1.0 - p.y);
        float body = length(vec2(p.x * (1.15 - .35 * p.y), p.y));
        mask = (1.0 - smoothstep(.2, 1.0, body + turbulence * .22));
        core = pow(max(0.0, 1.0 - body * 1.8), 2.0);
    }
    else if (shape == 1)
    {
        mask = (1.0 - smoothstep(.05, 1.0, abs(p.x))) *
               (1.0 - smoothstep(.3, 1.0, abs(p.y)));
        core = .65;
    }
    else if (shape == 6)
    {
        mask = (1.0 - smoothstep(.2, 1.0, radius)) * (.4 + turbulence * .6);
    }
    else if (shape == 8)
    {
        // A narrow thrust narrows to a hot point at the far end of the strip.
        float forward = (p.y + 1.0) * .5;
        float width = mix(.85, .06, forward);
        mask = (1.0 - smoothstep(width * .25, width, abs(p.x)))
               * smoothstep(0.0, .12, forward) * (1.0 - smoothstep(.92, 1.0, forward));
        core = .85;
    }
    else if (shape == 9)
    {
        // Persistent boss seal: hollow center, two rings and rotating ember glyphs.
        float outer = 1.0 - smoothstep(.018, .05, abs(radius - .86));
        float inner = 1.0 - smoothstep(.012, .035, abs(radius - .61));
        float glyph = pow(max(0.0, cos(angle * 8.0 + phase * 6.2831853)), 24.0)
                      * smoothstep(.64, .70, radius) * (1.0 - smoothstep(.80, .85, radius));
        mask = max(outer * .75, max(inner * .4, glyph));
        core = glyph * .8 + outer * .3;
    }
    else if (shape == 10)
    {
        // Eight/twelve real shot lanes, with no time-dependent rotation of their aim.
        float rays = pow(max(0.0, cos(angle * v_Shape.z)), 80.0);
        float span = smoothstep(.06, .14, radius) * (1.0 - smoothstep(.96, 1.0, radius));
        mask = rays * span * (.3 + .7 * phase);
        core = rays * .45;
    }
    else if (shape == 11)
    {
        // Rift warning remains fixed at the locked impact point until the actual hit.
        float edge = 1.0 - smoothstep(.018, .04, abs(radius - .96));
        float closing = 1.0 - smoothstep(.018, .04, abs(radius - mix(.9, .24, phase)));
        float sigils = pow(max(0.0, cos(angle * 6.0)), 28.0)
                       * smoothstep(.36, .45, radius) * (1.0 - smoothstep(.76, .87, radius));
        float veil = (1.0 - smoothstep(0.0, 1.0, radius)) * .055 * phase;
        mask = max(edge, max(closing * .75, max(sigils * .55, veil)));
        core = edge * .35 + closing * .5;
    }
    else if (shape == 12)
    {
        // The demon fires at exact .18-radian intervals: three or five lanes.
        float delta = abs(angle - round(angle / .18) * .18);
        float lane = 1.0 - smoothstep(.012, .035, delta);
        float sector = 1.0 - smoothstep(v_Shape.z + .02, v_Shape.z + .08, abs(angle));
        float span = smoothstep(.06, .14, radius) * (1.0 - smoothstep(.96, 1.0, radius));
        mask = (lane * (.3 + .7 * phase) + .035) * sector * span;
        core = lane * .45;
    }
    else if (shape == 13)
    {
        // Vertical corruption flame, paired with world-space cracks at the impact point.
        float taper = mix(.18, .9, clamp((p.y + 1.0) * .5, 0.0, 1.0));
        float sway = sin(p.y * 7.0 - phase * 12.0) * .10;
        float edge = 1.0 - smoothstep(taper * .25, taper, abs(p.x + sway));
        float tips = 1.0 - smoothstep(.65, 1.0, abs(p.y));
        mask = edge * tips * (.45 + turbulence * .55);
        core = pow(max(0.0, 1.0 - abs(p.x + sway) / (taper * .45)), 2.0) * tips;
    }
    else if (shape == 14)
    {
        // A hollow projectile ring with a hot edge and a soft halo.
        float distanceToRing = abs(radius - .72);
        core = 1.0 - smoothstep(.018, .08, distanceToRing);
        float halo = 1.0 - smoothstep(.035, .21, distanceToRing);
        mask = max(core, halo * .45);
    }
    else
    {
        float sector = 1.0 - smoothstep(v_Shape.z - .08, v_Shape.z, abs(angle));
        if (v_Shape.z > 3.13) sector = 1.0;
        float ring = 1.0 - smoothstep(.02, .10, abs(radius - .82 + .025 * turbulence));
        if (shape == 2)
            mask = ring * sector;
        else if (shape == 3)
        {
            float sweep = clamp((angle / max(.1, v_Shape.z) + 1.0) * .5, 0.0, 1.0);
            float flameEdge = .76 + .13 * turbulence + .035 * sin(angle * 15.0 - phase * 18.0);
            float flame = (1.0 - smoothstep(.025, .14, abs(radius - flameEdge)))
                          * (.35 + .65 * turbulence);
            mask = max(ring * .7, flame) * sector * (.25 + .75 * sweep);
        }
        else if (shape == 4)
        {
            float inner = 1.0 - smoothstep(.012, .035, abs(radius - .53));
            float spokes = pow(max(0.0, cos(angle * 8.0)), 28.0) *
                           smoothstep(.54, .62, radius) * (1.0 - smoothstep(.75, .84, radius));
            mask = max(ring, max(inner, spokes));
        }
        else if (shape == 5)
        {
            // Stable jagged branches open outward from the hammer's contact point.
            float crack = fissureDistance(p);
            float reveal = 1.0 - smoothstep(clamp(phase * 4.5, 0.0, 1.0),
                                          clamp(phase * 4.5, 0.0, 1.0) + .06, radius);
            mask = (1.0 - smoothstep(.012, .04, crack)) * reveal;
            core = (1.0 - smoothstep(.003, .013, crack)) * reveal;
        }
        if (shape != 5) core = mask * .7;
    }
    float alpha = clamp(mask * v_Color.a, 0.0, 1.0);
    if (alpha < .002) discard;
    // The instance color carries its emission palette, preserving a single mixed-color batch.
    vec3 hotColor = v_Color.b > v_Color.r ? vec3(5.0, 1.4, 8.0) : vec3(7.0, 3.5, .7);
    vec3 rgb = mix(v_Color.rgb, hotColor, core * .7);
    if (shape == 5) rgb = mix(vec3(.025, .012, .008), rgb, core);
    if (!u_LinearScene) rgb = vec3(1.0) - exp(-rgb);
    // Premultiplied alpha preserves HDR edges without dark fringes.
    color = vec4(rgb * alpha, alpha);
}
