// Thin glass. It adds the room mirrored in it and, at grazing angles where light has to go a
// long way through the wall, replaces what is behind by the room from a bent direction. That is
// why real glass has bright edges on a dark bench and dark edges in front of a window.
#include "common.gdshaderinc"

uniform vec3 color = vec3(0.88, 0.95, 0.94);
uniform float mirror = 1.0;   // strength of reflections
uniform float edge_from = 0.62; // grazing angle (0 facing, 1 edge-on) where the bent edge begins
uniform float edge_share = 0.8;
uniform float haze = 0.03;    // share taken away over the whole surface
uniform float milk = 0.0;     // milky plastic: own colour instead of clear

instance uniform vec4 extra : instance_index(1) = vec4(0.0, 0.0, 0.0, 0.0); // x: mist, y: from this height

varying vec3 at;
varying vec3 n;
varying vec3 local;
varying vec3 light;

void vertex() {
	local = VERTEX;
	at = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
	n = mat3(MODEL_MATRIX) * NORMAL;
	light = tint.rgb * COLOR.rgb;
}

#ifdef CLOSE
uniform sampler2D screen : hint_screen_texture, filter_linear_mipmap, repeat_disable;
#endif

void fragment() {
	vec3 eye = normalize(at - CAMERA_POSITION_WORLD);
	vec3 normal = normalize(n);
	normal = faceforward(normal, eye, normal);
	float facing = clamp(-dot(eye, normal), 0.0, 1.0);
	float share = clamp((0.055 + 0.9 * fresnel(facing)) * mirror, 0.0, 1.0);
	vec3 mirrored = room_seen(at, reflect(eye, normal), 0.0, light);
	// Bright windows and lamps give the crisp glints that make glass read as glass.
	vec3 c = mirrored * (0.6 + 1.1 * mirrored);
	float edge = smoothstep(edge_from, 1.0, 1.0 - facing) * edge_share;
	vec3 bent;
#ifdef CLOSE
	vec2 shift = (VIEW_MATRIX * vec4(normal, 0.0)).xy * (1.0 - facing) * 0.035;
	bent = undo_tone(textureLod(screen, clamp(SCREEN_UV + shift, vec2(0.0), vec2(1.0)), 1.0).rgb) * 0.92;
#else
	bent = room_seen(at, normalize(eye + normal * 0.75), 2.5, light);
#endif
	bent *= color * 0.9;
	// Seen from above, in front of a dark bench, walls shine at their edges: light from the room
	// is led along the glass and comes out there. So do rims, which face the lamps.
	float above = smoothstep(-0.08, -0.32, eye.y) * smoothstep(0.7, 1.0, mirror) * (1.0 - milk);
	// From further away an edge is thinner than a pixel, so it counts for more.
	float away = smoothstep(0.7, 2.2, distance(at, CAMERA_POSITION_WORLD));
	float led = above * smoothstep(mix(0.35, 0.05, away), mix(0.95, 0.8, away), 1.0 - facing);
	float rim = above * smoothstep(0.3, 0.85, normal.y) * mix(0.45, 0.9, away);
	bent = max(bent, color * light * led * 1.05);
	edge = max(edge, max(led * mix(0.62, 0.7, away), rim));
	bent = mix(bent, max(bent, color * light), rim);
	vec3 own = color * light * max(milk, 0.75 * above);
	float dust = haze + 0.04 * above * away;
	float through = (1.0 - edge) * (1.0 - dust);
	vec3 sum = bent * edge + own * dust * (1.0 - edge);
	if (extra.x > 0.0) {
		// Fine droplets on the cooler wall above hot Contents.
		vec2 wall = vec2(atan(local.x, local.z) * 28.0, local.y * 900.0);
		float drops = value_noise(wall) * 0.6 + value_noise(wall * 2.7) * 0.4;
		float mist = extra.x * smoothstep(extra.y, extra.y + 0.012, local.y) * smoothstep(0.25, 0.7, drops);
		sum = mix(sum, light * 0.95, mist * 0.45);
		through *= 1.0 - mist * 0.45;
	}
	float glow = tint.a * (0.04 + 0.55 * (1.0 - facing) * (1.0 - facing));
	float hidden = 1.0 - through * (1.0 - share);
	sum = sum * (1.0 - share) + c * share + HIGHLIGHT * glow;
	hidden = min(hidden + glow, 1.0);
	ALBEDO = sum / max(hidden, 0.001);
	ALPHA = hidden;
}
