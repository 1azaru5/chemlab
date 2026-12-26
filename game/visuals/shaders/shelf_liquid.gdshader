shader_type spatial;
render_mode unshaded, blend_mul, cull_front, depth_draw_never, shadows_disabled, fog_disabled;
// The same for many Containers in one MultiMesh.
#define SHELF
#include "liquid.gdshaderinc"

void fragment() {
	Way w = trace();
	if (w.total <= 0.0) {
		discard;
	}
	ALBEDO = undo_tone(shown_share(taken(w, 1.0)));
	ALPHA = 1.0;
}
