// Dot Image for OBS: a filter that redraws any source or scene as dots, on the GPU.
#include <obs-module.h>
#include <graphics/vec2.h>
#include <graphics/vec4.h>

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE("dotimage-obs", "en-US")
#ifndef DOTIMAGE_VERSION
#define DOTIMAGE_VERSION "dev"
#endif

MODULE_EXPORT const char *obs_module_name(void)
{
	return "Dot Image";
}

MODULE_EXPORT const char *obs_module_description(void)
{
	return "Dot Image: redraws any source or scene as a grid of dots";
}

// (palette list values 0 and 1 are "from the picture" and "one colour"; the rest are the shader's palettes + 1)
static const char *FLOATS[] = {"pitch", "dot_size", "by_bright", "brightness", "contrast", "scanlines", "shimmer"};
#define N_FLOATS (sizeof(FLOATS) / sizeof(FLOATS[0]))

struct dots {
	obs_source_t *ctx;
	gs_effect_t *effect;
	float f[N_FLOATS];
	float shape, palette, one_colour, invert, stagger, clock;
	struct vec4 colour, backdrop;
};

static const char *dots_name(void *unused)
{
	UNUSED_PARAMETER(unused);
	return obs_module_text("DotImage");
}

static void dots_update(void *data, obs_data_t *s)
{
	struct dots *d = data;
	for (size_t i = 0; i < N_FLOATS; i++)
		d->f[i] = (float)obs_data_get_double(s, FLOATS[i]);
	// (settings files can be edited by hand: keep the spacing and size sane)
	if (!(d->f[0] >= 1.0f))
		d->f[0] = 1.0f;
	if (!(d->f[1] >= 0.0f))
		d->f[1] = 0.0f;
	d->shape = (float)obs_data_get_int(s, "shape");
	long long pal = obs_data_get_int(s, "palette");
	d->one_colour = pal == 1 ? 1.0f : 0.0f;
	d->palette = pal >= 2 ? (float)(pal - 1) : 0.0f;
	d->invert = obs_data_get_bool(s, "invert") ? 1.0f : 0.0f;
	d->stagger = obs_data_get_bool(s, "stagger") ? 1.0f : 0.0f;
	vec4_from_rgba(&d->colour, (uint32_t)obs_data_get_int(s, "colour"));
	switch (obs_data_get_int(s, "backdrop")) {
	case 1: vec4_set(&d->backdrop, 0.0f, 0.0f, 0.0f, 1.0f); break;
	case 2: vec4_set(&d->backdrop, 0.0f, 1.0f, 0.0f, 1.0f); break;
	case 3: vec4_set(&d->backdrop, 1.0f, 0.0f, 1.0f, 1.0f); break;
	case 4: vec4_set(&d->backdrop, 0.0f, 0.0f, 1.0f, 1.0f); break;
	default: vec4_zero(&d->backdrop);
	}
}

static void *dots_create(obs_data_t *settings, obs_source_t *source)
{
	struct dots *d = bzalloc(sizeof(*d));
	d->ctx = source;
	char *path = obs_module_file("dotimage.effect");
	char *err = NULL;
	obs_enter_graphics();
	d->effect = gs_effect_create_from_file(path, &err);
	obs_leave_graphics();
	if (!d->effect)
		blog(LOG_ERROR, "[dotimage] the shader did not load (%s): %s", path ? path : "file not found", err ? err : "");
	bfree(err);
	bfree(path);
	dots_update(d, settings);
	return d;
}

static void dots_destroy(void *data)
{
	struct dots *d = data;
	obs_enter_graphics();
	gs_effect_destroy(d->effect);
	obs_leave_graphics();
	bfree(d);
}

static void dots_tick(void *data, float seconds)
{
	struct dots *d = data;
	d->clock += seconds;
	if (d->clock > 3600.0f)
		d->clock -= 3600.0f;
}

static void setf(gs_effect_t *e, const char *name, float v)
{
	gs_eparam_t *p = gs_effect_get_param_by_name(e, name);
	if (p)
		gs_effect_set_float(p, v);
}

static void dots_render(void *data, gs_effect_t *unused)
{
	UNUSED_PARAMETER(unused);
	struct dots *d = data;
	obs_source_t *target = obs_filter_get_target(d->ctx);
	uint32_t w = obs_source_get_base_width(target);
	uint32_t h = obs_source_get_base_height(target);
	if (!d->effect || !w || !h) {
		obs_source_skip_video_filter(d->ctx);
		return;
	}
	if (!obs_source_process_filter_begin(d->ctx, GS_RGBA, OBS_ALLOW_DIRECT_RENDERING))
		return;

	gs_effect_t *e = d->effect;
	for (size_t i = 0; i < N_FLOATS; i++)
		setf(e, FLOATS[i], d->f[i]);
	setf(e, "shape", d->shape);
	setf(e, "palette_id", d->palette);
	setf(e, "one_colour", d->one_colour);
	setf(e, "invert", d->invert);
	setf(e, "stagger", d->stagger);
	setf(e, "clock", d->clock);
	struct vec2 size;
	vec2_set(&size, (float)w, (float)h);
	gs_effect_set_vec2(gs_effect_get_param_by_name(e, "size"), &size);
	gs_effect_set_vec4(gs_effect_get_param_by_name(e, "colour"), &d->colour);
	gs_effect_set_vec4(gs_effect_get_param_by_name(e, "backdrop"), &d->backdrop);

	// the shader gives colour with alpha already multiplied in
	gs_blend_state_push();
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
	obs_source_process_filter_end(d->ctx, e, 0, 0);
	gs_blend_state_pop();
}

static bool palette_changed(obs_properties_t *props, obs_property_t *p, obs_data_t *s)
{
	UNUSED_PARAMETER(p);
	obs_property_set_visible(obs_properties_get(props, "colour"), obs_data_get_int(s, "palette") == 1);
	return true;
}

static obs_properties_t *dots_properties(void *data)
{
	UNUSED_PARAMETER(data);
	obs_properties_t *props = obs_properties_create();
	obs_properties_add_float_slider(props, "pitch", obs_module_text("Spacing"), 3.0, 80.0, 0.5);
	obs_properties_add_float_slider(props, "dot_size", obs_module_text("DotSize"), 0.1, 1.6, 0.01);
	obs_properties_add_float_slider(props, "by_bright", obs_module_text("ByBright"), 0.0, 1.0, 0.01);

	obs_property_t *p = obs_properties_add_list(props, "shape", obs_module_text("Shape"), OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
	static const char *shapes[] = {"Shape.Circle", "Shape.Square", "Shape.Diamond", "Shape.Hexagon", "Shape.Triangle",
				       "Shape.Plus",   "Shape.Ring",   "Shape.Star",    "Shape.Print",   "Shape.Text"};
	for (int i = 0; i < 10; i++)
		obs_property_list_add_int(p, obs_module_text(shapes[i]), i);

	p = obs_properties_add_list(props, "palette", obs_module_text("Palette"), OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
	static const char *palettes[] = {"Palette.Source",  "Palette.One",      "Palette.Thermal", "Palette.Neon",
					 "Palette.Duotone", "Palette.Terminal", "Palette.Matrix",  "Palette.Amber"};
	for (int i = 0; i < 8; i++)
		obs_property_list_add_int(p, obs_module_text(palettes[i]), i);
	obs_property_set_modified_callback(p, palette_changed);
	obs_properties_add_color(props, "colour", obs_module_text("Colour"));

	obs_properties_add_float_slider(props, "brightness", obs_module_text("Brightness"), 0.2, 4.0, 0.01);
	obs_properties_add_float_slider(props, "contrast", obs_module_text("Contrast"), 0.2, 3.0, 0.01);

	p = obs_properties_add_list(props, "backdrop", obs_module_text("Backdrop"), OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
	static const char *backs[] = {"Backdrop.None", "Backdrop.Black", "Backdrop.Green", "Backdrop.Magenta", "Backdrop.Blue"};
	for (int i = 0; i < 5; i++)
		obs_property_list_add_int(p, obs_module_text(backs[i]), i);

	obs_properties_add_bool(props, "invert", obs_module_text("Invert"));
	obs_properties_add_bool(props, "stagger", obs_module_text("Stagger"));
	obs_properties_add_float_slider(props, "scanlines", obs_module_text("Scanlines"), 0.0, 1.0, 0.01);
	obs_properties_add_float_slider(props, "shimmer", obs_module_text("Shimmer"), 0.0, 0.3, 0.005);
	return props;
}

static void dots_defaults(obs_data_t *s)
{
	obs_data_set_default_double(s, "pitch", 10.0);
	obs_data_set_default_double(s, "dot_size", 1.0);
	obs_data_set_default_double(s, "by_bright", 1.0);
	obs_data_set_default_int(s, "shape", 0);
	obs_data_set_default_int(s, "palette", 0);
	obs_data_set_default_int(s, "colour", 0xFFFFFF);
	obs_data_set_default_double(s, "brightness", 1.0);
	obs_data_set_default_double(s, "contrast", 1.0);
	obs_data_set_default_int(s, "backdrop", 1);
	obs_data_set_default_bool(s, "invert", false);
	obs_data_set_default_bool(s, "stagger", false);
	obs_data_set_default_double(s, "scanlines", 0.0);
	obs_data_set_default_double(s, "shimmer", 0.0);
}

static struct obs_source_info dots_filter = {
	.id = "dotimage_filter",
	.type = OBS_SOURCE_TYPE_FILTER,
	.output_flags = OBS_SOURCE_VIDEO,
	.get_name = dots_name,
	.create = dots_create,
	.destroy = dots_destroy,
	.update = dots_update,
	.video_tick = dots_tick,
	.video_render = dots_render,
	.get_properties = dots_properties,
	.get_defaults = dots_defaults,
};

bool obs_module_load(void)
{
	obs_register_source(&dots_filter);
	blog(LOG_INFO, "[dotimage] Dot Image filter %s loaded", DOTIMAGE_VERSION);
	return true;
}
