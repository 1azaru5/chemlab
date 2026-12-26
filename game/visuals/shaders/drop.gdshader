shader_type spatial;
render_mode unshaded, blend_mix, depth_draw_never, shadows_disabled, fog_disabled;
// Drops. Falling mode: they swell at a tip and fall. Splash mode: they fly apart once.
#include "common.gdshaderinc"

uniform vec4 color = vec4(1.0, 1.0, 1.0, 0.0); // share let through by one drop, and cloudiness
uniform float clock = 0.0;     // seconds since the flow began
uniform float interval = 1.0;  // seconds between drops
uniform float count = 8.0;     // drops in the mesh
uniform float fall = 0.2;      // metres down to where they land
uniform float size = 0.0023;   // radius: a drop of 0.05 mL
uniform float burst = 0.0;     // more than 0: splash, with this speed in m/s

varying vec3 at;
varying vec3 n;

void vertex() {
	vec3 center;
	float s = size;
	vec3 shape = vec3(1.0);
	if (burst > 0.0) {
		vec4 dice = INSTANCE_CUSTOM;
		float turn = dice.x * TAU;
		float v = burst * (0.5 + dice.y);
		vec3 go = vec3(cos(turn) * v * 0.55, v * (0.8 + 0.5 * dice.z), sin(turn) * v * 0.55);
		center = go * clock - vec3(0.0, 4.905 * clock * clock, 0.0);
		s = size * (0.3 + 0.7 * dice.w) * (center.y > -fall ? 1.0 : 0.0);
	} else {
		float age = mod(clock + float(INSTANCE_ID) * interval, count * interval);
		float t = age - interval;
		if (t < 0.0) {
			s *= pow(max(age / interval, 0.001), 0.3333);
			center = vec3(0.0, -s * 0.9, 0.0);
			shape = vec3(0.92, 1.12, 0.92);
		} else {
			center = vec3(0.0, -4.905 * t * t - s, 0.0);
			s *= center.y > -fall ? 1.0 : 0.0;
		}
	}
	vec3 world = MODEL_MATRIX[3].xyz + center + VERTEX * 2.0 * s * shape;
	n = NORMAL;
	at = world;
	POSITION = PROJECTION_MATRIX * VIEW_MATRIX * vec4(world, 1.0);
}

void fragment() {
	vec3 eye = normalize(at - CAMERA_POSITION_WORLD);
	vec3 normal = normalize(n);
	float facing = clamp(-dot(eye, normal), 0.0, 1.0);
	// A drop shows the room upside down.
	vec3 bent = room_seen(at, normalize(eye - normal * 1.1), 1.0, tint.rgb) * color.rgb;
	bent = mix(bent, color.rgb * tint.rgb, color.a);
	vec3 mirrored = room_seen(at, reflect(eye, normal), 0.0, tint.rgb);
	ALBEDO = mix(bent, mirrored * (0.7 + 0.8 * mirrored), 0.05 + 0.9 * fresnel(facing));
	ALPHA = mix(0.70, 0.95, 1.0 - facing);
}
