shader_type spatial;
render_mode unshaded, blend_mix, cull_disabled, depth_draw_never, shadows_disabled, fog_disabled;
// The level surface of a liquid, curved up where it wets the wall. The lowest point of the curve
// is the height that the chemistry library reports, so the meniscus reads true against the marks.
#include "common.gdshaderinc"

uniform float top = 0.0;
uniform float radius = 0.03;
uniform vec2 half_size = vec2(1.0); // of a Container that is not round
uniform float highest = 1.0;   // the surface never leaves the Container
uniform float climb = 0.0024;  // how far the liquid climbs the wall
uniform vec2 slosh = vec2(0.0);
uniform float ripple = 0.0;    // height of rings, metres
uniform float vortex = 0.0;    // depth of the hollow made by stirring, metres
uniform float strength = 1.0;
uniform vec3 stain = vec3(1.0); // share of light left after one radius of this liquid
uniform vec4 cover = vec4(0.0); // cloudy liquid: its colour, and how much it hides

varying vec3 at;
varying vec3 n;
varying vec3 light;
varying float out_from;

const float REACH = 0.0021;

void vertex() {
	float u = VERTEX.x;
	float angle = VERTEX.z;
	vec2 dir = vec2(sin(angle), cos(angle));
	float r = radius * u;
	float base = exp(-radius / REACH);
	float wall = exp((r - radius) / REACH);
	float rise = climb * (wall - base) / (1.0 - base);
	float slope = climb * wall / REACH;
	float wave = r * 420.0 - TIME * 22.0;
	rise += ripple * sin(wave) * (1.0 - u * 0.5) + vortex * (u * u - 0.5);
	slope += ripple * 420.0 * cos(wave) + vortex * 2.0 * u / max(radius, 0.001);
	vec3 up = normalize(vec3(0.0, 1.0, 0.0) * mat3(MODEL_MATRIX));
	float way = up.y < 0.0 ? -1.0 : 1.0;
	vec2 tilt = up.xz / (way * max(abs(up.y), 0.3)) - slosh;
	vec2 p = clamp(dir * r, -half_size, half_size);
	float y = top + way * rise - way * dot(tilt, p) * way;
	VERTEX = vec3(p.x, clamp(y, 0.0003, highest), p.y);
	n = mat3(MODEL_MATRIX) * normalize(way * vec3(tilt.x - dir.x * slope, 1.0, tilt.y - dir.y * slope));
	at = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
	light = tint.rgb * COLOR.rgb;
	out_from = u;
}

void fragment() {
	vec3 eye = normalize(at - CAMERA_POSITION_WORLD);
	vec3 normal = normalize(n);
	float down = -dot(eye, normal);
	vec3 c;
	float share;
	if (down > 0.0) {
		share = 0.03 + 0.9 * fresnel(down);
		vec3 mirrored = room_seen(at, reflect(eye, normal), 0.0, light);
		c = mirrored * (0.7 + 0.9 * mirrored);
	} else {
		// From below, the surface is a mirror for every flat direction.
		share = mix(0.35, 0.8, smoothstep(0.75, 0.55, -down));
		vec3 inside = room_seen(at, reflect(eye, normal), 2.0, light) * 0.75;
		inside = mix(inside * stain, light * 1.15 * sqrt(stain), 0.6 * (1.0 - min(stain.r, min(stain.g, stain.b))));
		c = mix(inside, cover.rgb * light * 0.9, cover.a);
	}
	// The steep edge of the curve bends light away and shows as a dark line, as in a burette.
	float steep = smoothstep(0.80, 0.35, abs(normal.y)) * smoothstep(0.5, 0.95, out_from);
	c = mix(c, light * 0.16 * stain, steep * 0.75 * (1.0 - cover.a));
	share = max(share, steep * 0.6 * (1.0 - cover.a));
	// From a few steps away clear water would be lost on a dark bench. A thin bright line where it
	// meets the glass and a faint sheen show how full it is. Both are gone when seen from near.
	if (down > 0.0) {
		float away = smoothstep(0.6, 1.2, length(at - CAMERA_POSITION_WORLD));
		float line = smoothstep(0.78, 0.95, out_from) * 0.6;
		float seen = away * max(line, 0.14);
		c = mix(c, light * mix(vec3(1.25), stain, 0.5), seen / max(seen + share, 0.001));
		share = max(share, seen);
	}
	share *= strength;
	ALBEDO = c;
	ALPHA = share;
}
