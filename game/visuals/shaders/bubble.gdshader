shader_type spatial;
render_mode unshaded, blend_mix, cull_disabled, depth_draw_never, shadows_disabled, fog_disabled;
// Gas bubbles on their way up through the liquid. Placed and moved here from four random
// numbers for each one.
#include "common.gdshaderinc"

uniform vec2 cone = vec2(0.03, 0.0);
uniform float from = 0.0;     // height where bubbles form
uniform float top = 0.05;     // the liquid's surface
uniform float size = 0.0012;  // radius, metres
uniform float speed = 0.16;   // metres per second
uniform vec3 stain = vec3(1.0);

varying vec2 p;
varying float alive;

void vertex() {
	vec4 dice = INSTANCE_CUSTOM;
	float deep = max(top - from, 0.001);
	bool floats = dice.w > 0.72; // some rest at the surface before they burst
	float time = floats ? 0.5 + dice.x : deep / (speed * (0.7 + 0.6 * dice.z));
	float age = fract(TIME / max(time, 0.15) + dice.x);
	float y = floats ? top : from + deep * age;
	float r = max(cone.x + cone.y * y, 0.001);
	float turn = dice.y * TAU + floor(TIME / max(time, 0.15) + dice.x) * 2.4;
	float out_from = floats ? 0.86 + 0.1 * dice.z : sqrt(dice.z) * 0.86;
	vec3 pos = vec3(cos(turn) * r * out_from, y, sin(turn) * r * out_from);
	pos.x += floats ? 0.0 : sin(age * 30.0 + dice.x * 20.0) * size * 0.8;
	float s = min(size * (0.55 + 0.9 * dice.z) * (floats ? 1.0 : 0.7 + 0.5 * age), r * 0.8);
	alive = floats ? smoothstep(0.0, 0.1, age) * step(age, 0.96) : smoothstep(0.0, 0.05, age);
	p = VERTEX.xy * 2.0;
	vec3 world = (MODEL_MATRIX * vec4(pos, 1.0)).xyz;
	world += (INV_VIEW_MATRIX[0].xyz * VERTEX.x + INV_VIEW_MATRIX[1].xyz * VERTEX.y) * s * 2.0;
	POSITION = PROJECTION_MATRIX * VIEW_MATRIX * vec4(world, 1.0);
}

void fragment() {
	float d = length(p);
	if (d > 1.0) {
		discard;
	}
	float ring = smoothstep(0.5, 0.95, d);
	float glint = smoothstep(0.32, 0.12, length(p - vec2(-0.3, 0.42)));
	vec3 c = mix(tint.rgb * 0.30, vec3(0.92), smoothstep(-0.7, 0.8, p.y)) * stain;
	c = mix(c, vec3(1.15), glint);
	ALBEDO = c;
	ALPHA = clamp(ring * 0.62 + glint * 0.85 + 0.10, 0.0, 1.0) * alive * smoothstep(1.0, 0.9, d);
}
