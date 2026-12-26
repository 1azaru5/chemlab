shader_type spatial;
render_mode unshaded, blend_mix, depth_draw_never, shadows_disabled, fog_disabled;
// Liquid pouring from one point to another. It leaves flat, falls in a parabola and gets
// thinner as it speeds up, because the same volume passes every point.
#include "common.gdshaderinc"

uniform vec3 from = vec3(0.0, 0.2, 0.0); // world
uniform vec3 to = vec3(0.0);
uniform float flow = 10.0;    // mL per second
uniform vec3 stain = vec3(1.0); // share of light let through by 1 cm
uniform vec4 cover = vec4(1.0, 1.0, 1.0, 0.0);
uniform float start = 0.0;    // 0 to 1: how far the stream has already ended, from the top
uniform float reach = 1.0;    // 0 to 1: how far it has come

varying vec3 at;
varying vec3 n;
varying float thick;
varying float along;

void vertex() {
	float s = VERTEX.y + 0.5;
	s = 1.0 - s;
	along = s;
	vec3 way = to - from;
	float drop = max(-way.y, 0.004);
	float v0 = 0.10; // m/s downwards at the lip
	float whole = (-v0 + sqrt(v0 * v0 + 19.62 * drop)) / 9.81;
	float t = whole * s;
	vec3 p = from + vec3(way.x * s, -(v0 * t + 4.905 * t * t), way.z * s);
	vec3 v = vec3(way.x / whole, -(v0 + 9.81 * t), way.z / whole);
	float r = sqrt(flow * 1e-6 / (PI * max(length(v), 0.05)));
	r *= 1.0 + 0.10 * sin(s * 34.0 - TIME * 38.0) * smoothstep(0.1, 0.8, s);
	r *= 1.0 + 0.8 * smoothstep(0.05, 0.0, s);
	vec3 axis = normalize(v);
	vec3 side = normalize(cross(axis, vec3(0.31, 0.05, 0.95)));
	vec3 other = cross(axis, side);
	vec2 ring = normalize(VERTEX.xz + vec2(1e-6));
	n = side * ring.x + other * ring.y;
	thick = r;
	at = p + n * r;
	POSITION = PROJECTION_MATRIX * VIEW_MATRIX * vec4(at, 1.0);
}

void fragment() {
	if (along < start || along > reach) {
		discard;
	}
	vec3 eye = normalize(at - CAMERA_POSITION_WORLD);
	vec3 normal = normalize(n);
	float facing = clamp(-dot(eye, normal), 0.0, 1.0);
	vec3 clear = pow(stain, vec3(thick * 200.0 * max(facing, 0.2)));
	vec3 bent = room_seen(at, normalize(eye - normal * 1.0), 1.5, tint.rgb) * clear;
	// Like the liquid itself, the stream also gathers light from all sides.
	bent = mix(bent, tint.rgb * 1.3 * pow(clear, vec3(2.0)), 0.6);
	bent = mix(bent, cover.rgb * tint.rgb * (0.9 + 0.5 * facing), cover.a);
	vec3 mirrored = room_seen(at, reflect(eye, normal), 0.5, tint.rgb);
	ALBEDO = mix(bent, mirrored * (0.7 + 0.8 * mirrored), 0.05 + 0.9 * fresnel(facing));
	float tinted = 1.0 - min(clear.r, min(clear.g, clear.b));
	ALPHA = clamp(mix(0.38, 0.92, 1.0 - facing) + tinted + cover.a, 0.0, 0.97);
}
