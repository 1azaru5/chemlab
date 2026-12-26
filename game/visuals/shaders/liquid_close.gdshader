shader_type spatial;
render_mode unshaded, blend_mix, cull_front, depth_draw_never, shadows_disabled, fog_disabled;
// Contents of the one object in close-up: bends the real picture behind it.
#include "liquid.gdshaderinc"

uniform sampler2D screen : hint_screen_texture, filter_linear_mipmap, repeat_disable;

void fragment() {
	Way w = trace();
	if (w.total + w.solid <= 0.0) {
		discard;
	}
	vec4 b = body(w);
	vec3 c = b.rgb;
	if (b.a < 0.995) {
		vec3 clear = taken(w, 1.0);
		vec3 dir = mat3(MODEL_MATRIX) * (w.from_top ? w.dir : bend(w));
		vec3 behind;
		// Follow the bent ray to something about 30 cm away and look that point up on the screen.
		vec4 seen = PROJECTION_MATRIX * VIEW_MATRIX * vec4(at + dir * 0.3, 1.0);
		vec2 uv = seen.xy / max(seen.w, 1e-4) * 0.5 + 0.5;
		vec2 inner = smoothstep(vec2(0.0), vec2(0.06), uv) * smoothstep(vec2(1.0), vec2(0.94), uv);
		float on_screen = inner.x * inner.y * step(0.0, seen.w);
		vec3 room = room_seen(at, dir, 1.5, light) * clear;
		vec3 shown = textureLod(screen, clamp(uv, vec2(0.0), vec2(1.0)), 0.6).rgb;
		behind = mix(room, undo_tone(shown * shown_share(clear)), on_screen);
		vec3 gathered = light * 1.7 * taken(w, 0.7);
		behind = mix(behind, gathered, (w.from_top ? 0.12 : 0.22) * (1.0 - min(clear.r, min(clear.g, clear.b))));
		c = mix(behind, b.rgb, b.a);
	}
	ALBEDO = c;
	ALPHA = 1.0;
}
