shader_type spatial;
render_mode unshaded, blend_mix, depth_draw_never, shadows_disabled, fog_disabled;
// Spilled liquid or solid on the bench: a flat puddle with a rounded, irregular rim.
#include "common.gdshaderinc"

uniform float radius = 0.05;
uniform float grown = 1.0;       // 0 to 1 while it spreads
uniform float seed = 0.0;
uniform vec3 stain = vec3(1.0);  // share of light let through by 1 cm
uniform vec4 cover = vec4(1.0, 1.0, 1.0, 0.0);
uniform float dry = 0.0;         // 1: scattered solid

varying vec3 at;
varying vec2 p;
varying float unit;

float shape(vec2 q) {
	vec2 k = q * 1.7 + seed;
	return grown * (0.72 + 0.42 * (value_noise(k) - 0.35) + 0.14 * value_noise(k * 2.9)) - length(q);
}

void vertex() {
	p = VERTEX.xz * 2.4;
	VERTEX = vec3(p.x * radius, 0.0, p.y * radius);
	at = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
}

void fragment() {
	float d = shape(p);
	vec3 eye = normalize(at - CAMERA_POSITION_WORLD);
	if (dry > 0.5) {
		float grain = value_noise(p * radius * 1300.0);
		float a = smoothstep(-0.05, 0.45, d + (grain - 0.6) * 0.55);
		ALBEDO = cover.rgb * tint.rgb * 1.5 * (0.8 + 0.25 * grain);
		ALPHA = smoothstep(0.25, 0.55, a);
	} else {
		float inside = smoothstep(0.0, 0.02, d);
		// The rim is round, so its normal leans outwards and catches the light.
		vec2 e = vec2(0.03, 0.0);
		vec2 slope = vec2(shape(p + e.xy) - shape(p - e.xy), shape(p + e.yx) - shape(p - e.yx)) / 0.06;
		float rim = 1.0 - smoothstep(0.0, 0.10, d);
		vec3 local_n = normalize(vec3(-slope.x * rim * 0.9, 1.0, -slope.y * rim * 0.9));
		vec3 n = normalize(mat3(MODEL_MATRIX) * local_n);
		float share = 0.045 + 0.9 * fresnel(clamp(-dot(eye, n), 0.0, 1.0)) + 0.10 * rim;
		vec3 mirrored = room_seen(at, reflect(eye, n), 0.5, tint.rgb);
		float deep = 0.6 * smoothstep(0.0, 0.12, d); // there and back through 3 mm
		vec3 clear = pow(stain, vec3(deep));
		float tinted = 1.0 - min(clear.r, min(clear.g, clear.b));
		// Light scattered back by the bench is weak, so colour shows as a dark glaze.
		vec3 body = mix(pow(clear, vec3(1.6)) * tint.rgb * 0.62, cover.rgb * tint.rgb * 1.5, cover.a);
		float hidden = clamp(0.22 + tinted * 0.75 + cover.a, 0.0, 0.97);
		vec3 sum = body * hidden * (1.0 - share) + mirrored * (0.7 + 0.8 * mirrored) * share;
		float a = 1.0 - (1.0 - hidden) * (1.0 - share);
		ALBEDO = sum / a;
		ALPHA = a * inside;
	}
}
