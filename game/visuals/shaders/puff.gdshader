shader_type spatial;
render_mode unshaded, blend_mix, cull_disabled, depth_draw_never, shadows_disabled, fog_disabled;
// Steam and fumes: soft puffs that rise, drift and fade. Everything moves in this shader, so a
// cloud costs the processor nothing.
#include "common.gdshaderinc"

uniform vec4 color = vec4(1.0, 1.0, 1.0, 0.5);
uniform float strength = 0.0;
uniform float mouth = 0.02;   // radius where the puffs start
uniform float height = 0.18;
uniform float period = 2.6;   // seconds a puff lives
uniform float size = 0.03;
uniform float heavy = 0.0;    // 1: rolls over the rim and sinks

varying float fade;
varying vec2 p;
varying flat float seed;

void vertex() {
	vec4 dice = INSTANCE_CUSTOM;
	float age = fract(TIME / period + dice.x);
	float turn = dice.y * TAU;
	vec2 out_dir = vec2(cos(turn), sin(turn));
	vec3 pos;
	float rise = age * (1.6 - 0.6 * age);
	pos.xz = out_dir * mouth * sqrt(dice.z) * 0.8;
	pos.xz += vec2(sin(TIME * 0.9 + dice.w * 9.0 + age * 5.0), cos(TIME * 0.7 + dice.z * 9.0 + age * 4.0)) * 0.018 * age;
	pos.y = rise * height;
	vec3 roll = vec3(out_dir.x * mouth * (0.6 + 2.6 * age), height * (0.35 * sin(min(age * 2.4, 1.0) * PI) - 1.3 * age * age), out_dir.y * mouth * (0.6 + 2.6 * age));
	pos = mix(pos, roll, heavy);
	float wide = size * (0.45 + 1.5 * age);
	fade = smoothstep(0.0, 0.18, age) * (1.0 - smoothstep(0.35, 1.0, age)) * strength;
	seed = dice.w * 40.0;
	p = VERTEX.xy * 2.0;
	vec3 side = normalize(INV_VIEW_MATRIX[0].xyz);
	vec3 above = normalize(INV_VIEW_MATRIX[1].xyz);
	vec3 world = MODEL_MATRIX[3].xyz + pos + (side * VERTEX.x + above * VERTEX.y * 1.25) * wide * 2.0;
	POSITION = PROJECTION_MATRIX * VIEW_MATRIX * vec4(world, 1.0);
	if (fade < 0.004) {
		POSITION = vec4(2.0, 2.0, 2.0, 1.0);
	}
}

void fragment() {
	float round = clamp(1.0 - dot(p, p), 0.0, 1.0);
	float wisps = value_noise(p * 2.2 + vec2(seed, seed - TIME * 0.35));
	wisps = wisps * 0.65 + 0.35 * value_noise(p * 5.0 + vec2(seed, -TIME * 0.6));
	ALBEDO = color.rgb * mix(vec3(0.95), tint.rgb * 1.4, 0.45);
	ALPHA = round * round * smoothstep(0.12, 0.85, wisps) * fade * color.a;
}
