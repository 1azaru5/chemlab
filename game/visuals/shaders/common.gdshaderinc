// Shared by everything that draws Apparatus. All of it is unshaded: light comes from the room's
// light grid (tint) and from the room's panorama.
//
// Two facts about the Compatibility renderer that these shaders depend on:
// - It reads ALBEDO as an sRGB value, so colours, light and the panorama are multiplied as they
//   are, exactly like the room's own surfaces do.
// - Every surface is tone mapped before it is blended. Light that is let through is therefore
//   drawn with undo_tone(), which cancels the tone mapping of assets/room/environment.tres.
#include "res://assets/room/room_common.gdshaderinc"

// rgb: light at this place, from LabRoom.light_at. a: how strongly the object is highlighted.
instance uniform vec4 tint : instance_index(0) = vec4(0.6, 0.6, 0.6, 0.0);

const vec3 HIGHLIGHT = vec3(0.34, 0.62, 0.8);
const float BENCH = 0.33; // brightness of the bench below, as seen in glass and liquid

// Room seen in a direction. Downwards that is the bench under the object, not the far floor.
vec3 room_seen(vec3 position, vec3 direction, float blur, vec3 light) {
	vec3 room = room_reflection(position, direction, blur);
	return mix(room, light * BENCH, smoothstep(-0.02, -0.22, direction.y));
}

// Light from all around on a surface that faces along n, with the room's average as 1.
vec3 light_from(vec3 position, vec3 n) {
	vec3 side = room_reflection(position, n, 6.5);
	vec3 around = textureLod(room_panorama, vec2(0.5), 10.0).rgb;
	float share = clamp(dot(side, vec3(0.333)) / max(dot(around, vec3(0.333)), 0.05), 0.45, 1.6);
	// Measured in the room's light grid above a bench: a surface facing up gets about 1.6 times
	// the average of all directions, and one facing down a third of it.
	return vec3(mix(1.0, share, 0.5) * (n.y < 0.0 ? 1.28 + 0.9 * n.y : 1.28 + 0.34 * n.y));
}

float fresnel(float facing) {
	float k = 1.0 - clamp(facing, 0.0, 1.0);
	return k * k * k * k * k;
}

vec3 to_srgb(vec3 c) {
	return max(1.055 * pow(max(c, vec3(0.0)), vec3(0.416666667)) - 0.055, vec3(0.0));
}

vec3 to_linear(vec3 c) {
	return c * (c * (c * 0.305306011 + 0.682171111) + 0.012522878);
}

// The ALBEDO that ends up as the colour `shown` (sRGB, 0 to 1) on the screen. Inverse of Godot's
// AgX curve for white 16.29, contrast 1.25 and exposure 1.25.
vec3 undo_tone(vec3 shown) {
	const mat3 outset_inverse = mat3(
			vec3(0.57077452, 0.13061901, 0.08906698),
			vec3(0.37761592, 0.84296064, 0.18740467),
			vec3(0.05160956, 0.02642036, 0.72352835));
	const mat3 inset_inverse = mat3(
			vec3(2.11447339, -0.37050427, -0.16593140),
			vec3(-1.02737847, 1.55292618, -0.25471553),
			vec3(-0.08709492, -0.18242192, 1.42064693));
	vec3 y = clamp(outset_inverse * to_linear(shown), vec3(0.0), vec3(0.996));
	vec3 toe = pow(0.534111561 * y / (1.0 - y), vec3(0.8));
	vec3 s = (y - 0.18) / 0.82;
	vec3 shoulder = 0.18 + (0.82 / 1.025) * s / (1.0 - min(s, vec3(0.996)));
	vec3 x = mix(shoulder, toe, lessThan(y, vec3(0.18)));
	return to_srgb(inset_inverse * x / 1.25);
}

// Share of a displayed colour that is left when the share t of the light gets through.
vec3 shown_share(vec3 t) {
	return pow(max(t, vec3(1e-5)), vec3(0.45));
}

float hash(vec2 p) {
	vec3 q = fract(vec3(p.xyx) * 0.1031);
	q += dot(q, q.yzx + 33.33);
	return fract((q.x + q.y) * q.z);
}

float value_noise(vec2 p) {
	vec2 i = floor(p);
	vec2 f = fract(p);
	f = f * f * (3.0 - 2.0 * f);
	return mix(mix(hash(i), hash(i + vec2(1.0, 0.0)), f.x),
			mix(hash(i + vec2(0.0, 1.0)), hash(i + vec2(1.0, 1.0)), f.x), f.y);
}
