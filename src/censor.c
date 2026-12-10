// Censor: hides part of the picture behind big pixels, a blur, a bar, or a bar with a word on it ("CENSORED").
// The part is a box you place, wherever things move, or the whole picture. With "Follow the Trigger" it comes
// on cue (a bar over your mouth when you shout, say).
#include "common.h"
#include <ctype.h>
#include <math.h>
#include <string.h>

// letters 5 wide and 7 high, top row first
static const char *const font_chars = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789!?.-*#@$";
static const uint8_t font[][7] = {
	{0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}, {0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E},
	{0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E}, {0x1E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1E},
	{0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F}, {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10},
	{0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F}, {0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11},
	{0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E}, {0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0C},
	{0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11}, {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F},
	{0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11}, {0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11},
	{0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}, {0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10},
	{0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D}, {0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11},
	{0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E}, {0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04},
	{0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}, {0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04},
	{0x11, 0x11, 0x11, 0x15, 0x15, 0x1B, 0x11}, {0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11},
	{0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04}, {0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F},
	{0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E}, {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E},
	{0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F}, {0x1E, 0x01, 0x01, 0x0E, 0x01, 0x01, 0x1E},
	{0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02}, {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E},
	{0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E}, {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08},
	{0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E}, {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C},
	{0x04, 0x04, 0x04, 0x04, 0x04, 0x00, 0x04}, {0x0E, 0x11, 0x01, 0x02, 0x04, 0x00, 0x04},
	{0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C}, {0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00},
	{0x00, 0x15, 0x0E, 0x1F, 0x0E, 0x15, 0x00}, {0x0A, 0x0A, 0x1F, 0x0A, 0x1F, 0x0A, 0x0A},
	{0x0E, 0x11, 0x17, 0x15, 0x17, 0x10, 0x0E}, {0x04, 0x0F, 0x14, 0x0E, 0x05, 0x1E, 0x04},
};

struct censor {
	obs_source_t *ctx;
	struct mt_follow follow; // "Follow the Trigger"
	gs_effect_t *effect;     // censor.effect
	gs_effect_t *mfx;        // motion-trail.effect: the movement memory
	gs_texrender_t *cur, *small;
	struct mt_memory mem;
	gs_texture_t *word;
	char *text, *shown; // the word wanted, and the one `word` holds
	float word_aspect;
	uint32_t w, h;
	uint64_t frame;
	int style, area;
	bool oval;
	float x, y, bw, bh, block, blur, fade, sensitivity;
	struct vec4 bar, ink;
};

static const char *censor_name(void *unused)
{
	UNUSED_PARAMETER(unused);
	return obs_module_text("Censor");
}

// (in the graphics context) the word as a small picture: a letter is 5 x 7, one apart, one of room all round
static void make_word(struct censor *c)
{
	if (c->shown && strcmp(c->shown, c->text) == 0 && c->word)
		return;
	gs_texture_destroy(c->word);
	c->word = NULL;
	bfree(c->shown);
	c->shown = bstrdup(c->text);
	size_t n = strlen(c->text);
	n = n > 40 ? 40 : n;
	uint32_t tw = (uint32_t)(n ? n * 6 + 1 : 2), th = 9;
	uint8_t *px = bzalloc((size_t)tw * th * 4);
	for (size_t i = 0; i < n; i++) {
		const char *at = strchr(font_chars, toupper((unsigned char)c->text[i]));
		if (!at || !*at)
			continue;
		const uint8_t *g = font[at - font_chars];
		for (int y = 0; y < 7; y++)
			for (int x = 0; x < 5; x++)
				if (g[y] & (0x10 >> x))
					memset(px + ((size_t)(y + 1) * tw + i * 6 + 1 + (size_t)x) * 4, 255, 4);
	}
	const uint8_t *data = px;
	c->word = gs_texture_create(tw, th, GS_RGBA, 1, &data, 0);
	bfree(px);
	c->word_aspect = (float)tw / (float)th;
}

static void censor_update(void *data, obs_data_t *s)
{
	struct censor *c = data;
	mt_follow_update(&c->follow, s);
	c->style = (int)obs_data_get_int(s, "censor_style");
	c->area = (int)obs_data_get_int(s, "censor_area");
	c->oval = obs_data_get_bool(s, "censor_oval");
	c->x = (float)obs_data_get_double(s, "censor_x") / 100.0f;
	c->y = (float)obs_data_get_double(s, "censor_y") / 100.0f;
	c->bw = (float)obs_data_get_double(s, "censor_w") / 100.0f;
	c->bh = (float)obs_data_get_double(s, "censor_h") / 100.0f;
	c->block = (float)obs_data_get_double(s, "censor_block");
	c->blur = (float)obs_data_get_double(s, "censor_blur");
	c->fade = (float)obs_data_get_double(s, "fade");
	c->sensitivity = (float)obs_data_get_double(s, "sensitivity");
	c->mem.steady = obs_data_get_bool(s, "steady");
	vec4_from_rgba(&c->bar, (uint32_t)obs_data_get_int(s, "censor_colour") | 0xFF000000);
	vec4_from_rgba(&c->ink, (uint32_t)obs_data_get_int(s, "censor_ink") | 0xFF000000);
	if (!(c->block >= 4.0f))
		c->block = 4.0f;
	if (!(c->blur >= 2.0f))
		c->blur = 2.0f;
	if (!(c->fade >= 0.1f))
		c->fade = 0.1f;
	bfree(c->text);
	c->text = bstrdup(obs_data_get_string(s, "censor_text"));
}

static void *censor_create(obs_data_t *settings, obs_source_t *source)
{
	struct censor *c = bzalloc(sizeof(*c));
	c->ctx = source;
	c->effect = mt_load_effect("censor.effect");
	c->mfx = mt_load_effect("motion-trail.effect");
	obs_enter_graphics();
	c->cur = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
	c->small = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
	obs_leave_graphics();
	mt_memory_init(&c->mem);
	censor_update(c, settings);
	return c;
}

static void censor_destroy(void *data)
{
	struct censor *c = data;
	obs_enter_graphics();
	gs_effect_destroy(c->effect);
	gs_effect_destroy(c->mfx);
	gs_texrender_destroy(c->cur);
	gs_texrender_destroy(c->small);
	gs_texture_destroy(c->word);
	obs_leave_graphics();
	mt_memory_free(&c->mem);
	bfree(c->text);
	bfree(c->shown);
	mt_follow_free(&c->follow);
	bfree(c);
}

static void censor_draw(void *data, gs_effect_t *unused)
{
	UNUSED_PARAMETER(unused);
	struct censor *c = data;
	uint32_t w, h;
	if (!mt_target_size(c->ctx, &w, &h) || !c->effect || !c->mfx) {
		obs_source_skip_video_filter(c->ctx);
		return;
	}
	if (w != c->w || h != c->h) {
		c->w = w;
		c->h = h;
		c->mem.fresh = true;
		c->mem.have = false;
	}
	gs_effect_t *e = c->effect;
	// the blur's small copy: the smaller, the more blurred
	float shrink = fmaxf(2.0f, c->blur / 2.0f);
	uint32_t sw = (uint32_t)fmaxf(2.0f, (float)w / shrink), sh = (uint32_t)fmaxf(2.0f, (float)h / shrink);
	float dt = 0.0f;
	if (mt_new_frame(&c->frame, &dt) || !gs_texrender_get_texture(c->cur)) {
		if (mt_take_picture(c->ctx, c->cur, w, h)) {
			gs_texture_t *pic = gs_texrender_get_texture(c->cur);
			if (c->area == 1)
				mt_memory_step(&c->mem, c->mfx, pic, w, h, dt, c->fade, c->sensitivity);
			if (c->style == 1) {
				mt_settex(e, "image", pic);
				mt_draw_into(c->small, sw, sh, e, "Copy", pic);
			}
		}
	}
	gs_texture_t *pic = gs_texrender_get_texture(c->cur);
	if (!pic)
		return;
	make_word(c);
	gs_texture_t *mem = c->area == 1 ? mt_memory_texture(&c->mem) : NULL;
	gs_texture_t *small = c->style == 1 ? gs_texrender_get_texture(c->small) : NULL;
	struct vec4 box;
	vec4_set(&box, c->x, c->y, c->bw, c->bh);
	mt_settex(e, "image", pic);
	mt_settex(e, "small", small ? small : pic);
	mt_settex(e, "state", mem ? mem : pic);
	mt_settex(e, "word", c->word ? c->word : pic);
	mt_setf(e, "style", (float)c->style);
	// (where things move, before any movement is known: nowhere)
	mt_setf(e, "area", (float)c->area);
	mt_setv4(e, "box", &box);
	if (c->area == 1 && !mem) {
		vec4_set(&box, -9.0f, -9.0f, 0.0f, 0.0f);
		mt_setv4(e, "box", &box);
		mt_setf(e, "area", 0.0f);
	}
	mt_setf(e, "oval", c->oval ? 1.0f : 0.0f);
	mt_setf(e, "block", c->block);
	mt_setv2(e, "size", (float)w, (float)h);
	mt_setv2(e, "small_texel", 1.0f / (float)sw, 1.0f / (float)sh);
	mt_setv4(e, "bar_colour", &c->bar);
	mt_setv4(e, "word_colour", &c->ink);
	mt_setf(e, "word_aspect", c->word ? c->word_aspect : 1.0f);
	gs_blend_state_push();
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
	while (gs_effect_loop(e, "Draw"))
		gs_draw_sprite(pic, 0, w, h);
	gs_blend_state_pop();
}

static void censor_render(void *data, gs_effect_t *unused)
{
	struct censor *c = data;
	if (mt_follow_begin(&c->follow, c->ctx)) {
		censor_draw(data, unused);
		mt_follow_end(&c->follow, c->ctx, gs_texrender_get_texture(c->cur));
	} else {
		censor_draw(data, unused);
	}
}

static bool shape_changed(obs_properties_t *props, obs_property_t *p, obs_data_t *s)
{
	UNUSED_PARAMETER(p);
	long long style = obs_data_get_int(s, "censor_style"), area = obs_data_get_int(s, "censor_area");
	static const char *for_box[] = {"censor_x", "censor_y", "censor_w", "censor_h", "censor_oval"};
	static const char *for_moves[] = {"sensitivity", "fade", "steady"};
	for (size_t i = 0; i < 5; i++)
		obs_property_set_visible(obs_properties_get(props, for_box[i]), area == 0);
	for (size_t i = 0; i < 3; i++)
		obs_property_set_visible(obs_properties_get(props, for_moves[i]), area == 1);
	obs_property_set_visible(obs_properties_get(props, "censor_block"), style == 0 || area == 1);
	obs_property_set_visible(obs_properties_get(props, "censor_blur"), style == 1);
	obs_property_set_visible(obs_properties_get(props, "censor_colour"), style >= 2);
	obs_property_set_visible(obs_properties_get(props, "censor_text"), style == 3 && area != 1);
	obs_property_set_visible(obs_properties_get(props, "censor_ink"), style == 3 && area != 1);
	return true;
}

static obs_properties_t *censor_properties(void *data)
{
	UNUSED_PARAMETER(data);
	obs_properties_t *props = obs_properties_create();
	obs_property_t *p = obs_properties_add_list(props, "censor_style", obs_module_text("Censor.Style"), OBS_COMBO_TYPE_LIST,
						    OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(p, obs_module_text("Censor.Style.Pixels"), 0);
	obs_property_list_add_int(p, obs_module_text("Censor.Style.Blur"), 1);
	obs_property_list_add_int(p, obs_module_text("Censor.Style.Bar"), 2);
	obs_property_list_add_int(p, obs_module_text("Censor.Style.Word"), 3);
	obs_property_set_modified_callback(p, shape_changed);
	p = obs_properties_add_list(props, "censor_area", obs_module_text("Censor.Area"), OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(p, obs_module_text("Censor.Area.Box"), 0);
	obs_property_list_add_int(p, obs_module_text("Censor.Area.Moves"), 1);
	obs_property_list_add_int(p, obs_module_text("Censor.Area.All"), 2);
	obs_property_set_modified_callback(p, shape_changed);
	static const char *box[] = {"censor_x", "censor_y", "censor_w", "censor_h"};
	static const char *box_text[] = {"Censor.X", "Censor.Y", "Censor.W", "Censor.H"};
	for (int i = 0; i < 4; i++) {
		p = obs_properties_add_float_slider(props, box[i], obs_module_text(box_text[i]), i < 2 ? 0.0 : 1.0, 100.0, 0.1);
		obs_property_float_set_suffix(p, " %");
	}
	obs_properties_add_bool(props, "censor_oval", obs_module_text("Censor.Oval"));
	p = obs_properties_add_float_slider(props, "censor_block", obs_module_text("Censor.Block"), 4.0, 200.0, 1.0);
	obs_property_float_set_suffix(p, " px");
	p = obs_properties_add_float_slider(props, "censor_blur", obs_module_text("Censor.Blur"), 2.0, 200.0, 1.0);
	obs_property_float_set_suffix(p, " px");
	obs_properties_add_color(props, "censor_colour", obs_module_text("Censor.Colour"));
	obs_properties_add_text(props, "censor_text", obs_module_text("Censor.Text"), OBS_TEXT_DEFAULT);
	obs_properties_add_color(props, "censor_ink", obs_module_text("Censor.Ink"));
	obs_properties_add_float_slider(props, "sensitivity", obs_module_text("Sensitivity"), 0.0, 1.0, 0.01);
	p = obs_properties_add_float_slider(props, "fade", obs_module_text("Censor.Fade"), 0.1, 60.0, 0.1);
	obs_property_float_set_suffix(p, " s");
	obs_properties_add_bool(props, "steady", obs_module_text("Steady"));
	mt_follow_property(props);
	return props;
}

static void censor_defaults(obs_data_t *s)
{
	obs_data_set_default_int(s, "censor_style", 0);
	obs_data_set_default_int(s, "censor_area", 0);
	obs_data_set_default_double(s, "censor_x", 50.0);
	obs_data_set_default_double(s, "censor_y", 40.0);
	obs_data_set_default_double(s, "censor_w", 30.0);
	obs_data_set_default_double(s, "censor_h", 22.0);
	obs_data_set_default_bool(s, "censor_oval", false);
	obs_data_set_default_double(s, "censor_block", 24.0);
	obs_data_set_default_double(s, "censor_blur", 40.0);
	obs_data_set_default_int(s, "censor_colour", 0x000000);
	obs_data_set_default_string(s, "censor_text", "CENSORED");
	obs_data_set_default_int(s, "censor_ink", 0xFFFFFF);
	obs_data_set_default_double(s, "sensitivity", 0.5);
	obs_data_set_default_double(s, "fade", 1.0);
	obs_data_set_default_bool(s, "steady", true);
}

struct obs_source_info mt_censor = {
	.id = "motion_trail_censor",
	.type = OBS_SOURCE_TYPE_FILTER,
	.output_flags = OBS_SOURCE_VIDEO,
	.get_name = censor_name,
	.create = censor_create,
	.destroy = censor_destroy,
	.update = censor_update,
	.video_render = censor_render,
	.get_properties = censor_properties,
	.get_defaults = censor_defaults,
};
