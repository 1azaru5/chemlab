shader_type spatial;
render_mode unshaded, blend_mix, cull_front, depth_draw_never, shadows_disabled, fog_disabled;
// What Contents add to the picture: cloudiness, settled solid, and the room bent by the round
// body of liquid. Drawn after liquid_absorb.
#include "liquid.gdshaderinc"

uniform float lens = 1.0; // 0 leaves out the bent room

void fragment() {
	Way w = trace();
	if (w.total + w.solid <= 0.0) {
		discard;
	}
	vec4 b = body(w);
	vec3 c = b.rgb * b.a;
	float hidden = b.a;
	if (lens > 0.0 && b.a < 0.98) {
		float share = w.from_top ? 0.22 : mix(0.34, 0.85, smoothstep(0.5, 0.97, w.side));
		share *= lens * smoothstep(0.0, 0.004, w.total) * (1.0 - b.a);
		vec3 dir = mat3(MODEL_MATRIX) * bend(w);
		// Coloured liquid also gathers light from all sides, which has gone part of the way.
		vec3 through = taken(w, 1.0);
		float dyed = 1.0 - min(through.r, min(through.g, through.b));
		share *= mix(0.55, 1.0, max(dyed, smoothstep(0.6, 0.97, w.side)));
		vec3 gathered = light * 1.7 * taken(w, 0.7);
		c += mix(room_seen(at, dir, 2.0, light) * through, gathered, 0.6 * dyed) * share;
		hidden += share;
	}
	ALBEDO = c / max(hidden, 0.001);
	ALPHA = clamp(hidden, 0.0, 1.0);
}
