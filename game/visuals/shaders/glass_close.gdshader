shader_type spatial;
render_mode unshaded, blend_mix, depth_draw_never, shadows_disabled, fog_disabled;
// Glass of the one object in close-up: its edges bend the real picture behind them.
#define CLOSE
#include "glass.gdshaderinc"
