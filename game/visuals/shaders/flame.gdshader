shader_type spatial;
render_mode unshaded, blend_add, cull_disabled, depth_draw_never, shadows_disabled, fog_disabled;
// A burner's blue flame with its inner cone, or the restless flame of burning Contents.
#include "common.gdshaderinc"

uniform vec3 color = vec3(0.3, 0.5, 1.0);
uniform float strength = 1.0;
uniform float height = 0.09;
uniform float width = 0.012;    // half width at its base
uniform float ceiling = 10.0;   // free height above; the flame spreads out below an obstacle
uniform float wild = 0.0;       // 0 burner, 1 burning Contents

varying vec2 p; // x in half widths, y from 0 to 1 over the height

void vertex() {
	vec3 base = MODEL_MATRIX[3].xyz;
	vec3 to_eye = CAMERA_POSITION_WORLD - base;
	vec3 side = normalize(vec3(to_eye.z, 0.0, -to_eye.x) + vec3(1e-5, 0.0, 0.0));
	float tall = min(height, ceiling);
	p = vec2(VERTEX.x * 8.0, VERTEX.y + 0.5);
	vec3 world = base + side * p.x * width + vec3(0.0, p.y * tall, 0.0);
	POSITION = PROJECTION_MATRIX * VIEW_MATRIX * vec4(world, 1.0);
}

void fragment() {
	float y = p.y * min(1.0, ceiling / height);
	float x = p.x;
	float flicker = value_noise(vec2(y * 3.0 - TIME * 7.0, 2.0)) - 0.5;
	vec3 c;
	if (wild < 0.5) {
		x += flicker * 0.5 * y;
		float tip = 1.0 + 0.10 * flicker;
		float half_width = (0.62 + 1.05 * smoothstep(0.0, 0.35, y)) * sqrt(clamp(1.0 - pow(y / tip, 2.2), 0.0, 1.0));
		float hit = smoothstep(0.72, 1.0, p.y) * step(ceiling, height * 0.98);
		half_width += hit * 2.2;
		float d = abs(x) / max(half_width, 0.02);
		// A hollow sheet of flame: brightest where one looks along it.
		float sheet = exp(-pow((d - 0.86) * 4.2, 2.0)) * 0.55 + (1.0 - smoothstep(0.55, 1.0, d)) * 0.20;
		sheet *= smoothstep(1.12, 0.9, d) * mix(1.0, 0.5, y) * (1.0 - 0.6 * hit * p.y);
		c = color * sheet * 0.95 + vec3(0.32, 0.18, 0.42) * sheet * 0.3 * y;
		// Inner cone of unburnt gas, with a sharp pale blue edge.
		float cone = (1.0 - y / (0.40 + 0.02 * flicker)) * 0.60;
		float rim = abs(x) - cone;
		float in_cone = step(0.0, cone) * smoothstep(0.10, -0.02, rim);
		c += vec3(0.28, 0.80, 1.0) * in_cone * (0.30 + 0.62 * exp(-pow(rim * 9.0, 2.0)));
	} else {
		float wave = value_noise(vec2(x * 0.9 + 5.0, y * 2.6 - TIME * 3.4)) - 0.5;
		float lick = value_noise(vec2(x * 2.3, y * 5.0 - TIME * 5.6)) - 0.5;
		x += (wave * 1.5 + lick * 0.6) * y;
		float body = 1.35 * sqrt(clamp(1.0 - y, 0.0, 1.0)) * (0.75 + 0.5 * smoothstep(0.0, 0.2, y));
		float d = abs(x) / max(body, 0.02);
		float fill = smoothstep(1.0, 0.25, d + 0.35 * max(lick, 0.0)) * (1.0 - smoothstep(0.55, 1.0, y));
		float hot = smoothstep(0.75, 0.0, d) * (1.0 - smoothstep(0.1, 0.75, y));
		c = color * fill * 0.95 + mix(color, vec3(1.0), 0.75) * hot * 0.8;
		c *= smoothstep(0.0, 0.10, y + 0.03);
	}
	// A faint halo, because bright things glow in the eye.
	float halo = exp(-dot(vec2(p.x * 0.55, (p.y - 0.4) * 2.4), vec2(p.x * 0.55, (p.y - 0.4) * 2.4)) * 1.6);
	halo *= smoothstep(4.0, 2.5, abs(p.x)) * smoothstep(0.0, 0.25, p.y) * smoothstep(1.0, 0.75, p.y);
	c += color * halo * 0.10;
	ALBEDO = c * strength;
}
