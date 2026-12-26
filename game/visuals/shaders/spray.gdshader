shader_type spatial;
render_mode unshaded, blend_mix, cull_disabled, depth_draw_never, shadows_disabled, fog_disabled, depth_test_disabled;
// Carbon dioxide snow and mist from the fire extinguisher: a jet of puffs that leaves the nozzle fast, slows down,
// widens and hangs in the air for a moment. Everything moves in this shader. It is always
// between the eyes and the target, so it needs no depth test, which would cut the puffs off flat.
#include "common.gdshaderinc"

uniform vec3 from = vec3(0.0); // world
uniform vec3 to = vec3(0.0, 0.0, -1.0);
uniform float clock = 0.0;     // seconds since the trigger was pulled
uniform float lasts = 1.5;     // seconds until it is let go

const float LIFE = 1.1;

varying float fade;
varying vec2 p;
varying flat float seed;

void vertex() {
	vec4 dice = INSTANCE_CUSTOM;
	// Every puff starts again and again while the trigger is held.
	float turn_of = clock / LIFE - dice.x;
	float born = (floor(turn_of) + dice.x) * LIFE;
	float age = fract(turn_of);
	bool here = turn_of >= 0.0 && born <= lasts;
	float s = 1.0 - pow(1.0 - age, 3.0);
	vec3 way = to - from;
	vec3 axis = normalize(way + vec3(1e-5));
	vec3 across = normalize(cross(axis, vec3(0.12, 1.0, 0.07)));
	vec3 other = cross(axis, across);
	float around = dice.y * TAU;
	vec3 pos = from + way * s;
	pos += (across * cos(around) + other * sin(around)) * sqrt(dice.z) * 0.22 * s;
	pos.y += 0.10 * age * age;
	float wide = 0.012 + 0.13 * s;
	fade = here ? smoothstep(0.0, 0.06, age) * (1.0 - smoothstep(0.45, 1.0, age)) : 0.0;
	seed = dice.w * 40.0;
	p = VERTEX.xy * 2.0;
	vec3 side = normalize(INV_VIEW_MATRIX[0].xyz);
	vec3 above = normalize(INV_VIEW_MATRIX[1].xyz);
	POSITION = PROJECTION_MATRIX * VIEW_MATRIX * vec4(pos + (side * VERTEX.x + above * VERTEX.y) * wide * 2.0, 1.0);
	if (fade < 0.004) {
		POSITION = vec4(2.0, 2.0, 2.0, 1.0);
	}
}

void fragment() {
	float round = clamp(1.0 - dot(p, p), 0.0, 1.0);
	float wisps = value_noise(p * 2.4 + vec2(seed, seed - clock * 0.8));
	wisps = wisps * 0.6 + 0.4 * value_noise(p * 5.5 + vec2(seed, -clock * 1.3));
	ALBEDO = vec3(0.97, 0.98, 1.0) * mix(vec3(0.85), tint.rgb * 1.3, 0.4) * (0.82 + 0.25 * wisps);
	ALPHA = round * smoothstep(0.05, 0.6, wisps + 0.25 * round) * fade * 0.75;
}
