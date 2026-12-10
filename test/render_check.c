// Windowless check: starts OBS's engine (no window, no sound), loads the plugin, puts the Motion Trail
// filters on a picture or video and saves the result as raw RGBA.
// render-check <plugin.so> <plugin data dir> <picture or .mp4> <out.rgba> [filter settings as JSON]
// Build: cmake --build build --target render-check
// Linux needs an X display (OBS's EGL graphics, no window is opened). Where OBS's own modules live differs per
// system; set these when the defaults (Arch Linux paths) are wrong:
//   CHECK_GRAPHICS   graphics module: libobs-opengl or libobs-d3d11
//   CHECK_CORE_BIN   folder holding image-source (and obs-ffmpeg) module files
//   CHECK_CORE_DATA  folder holding their data folders
//   CHECK_CHAIN        filters to put on, in order (default: dotimage_filter); each gets the same settings JSON
//   CHECK_RUN_MS     keep drawing for this long before the saved frame (for filters that remember, like Motion)
//   CHECK_EXPECT     "motion": the still parts must come out see-through and the moving part must not;
//                     "changed": the result must differ clearly from the picture with no filters;
//                     "same": the result must be the picture with no filters (a Trigger that is not set off);
//                     "empty": nothing may show (a source hidden by its Trigger)
//   CHECK_SECOND     a video to play as a second source called "mover" (for Motion Reveal's "source")
//   CHECK_SECOND_CHANNEL  also put "mover" on this OBS audio channel (1 = Desktop Audio, 3 = Mic/Aux), so it
//                    plays as if it were that device
//   CHECK_SOURCE     a source id (of the plugin): that source is made with the settings JSON and drawn, in place
//                    of the picture with filters on it (the picture argument is not used)
//   CHECK_FRAMES     a folder: every frame drawn is also saved there (0000.rgba ...), for animations
//   CHECK_TRANSITION a transition id: goes from the picture to CHECK_TRANSITION_TO (another picture), stopped at
//                    CHECK_T (0..1, default 0.5); the result must differ clearly from both pictures
// It fails (exit 1) if the result is empty or all one colour.
#include <obs.h>
#include <util/platform.h>
#include <util/dstr.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <util/bmem.h>
#ifdef __linux__
#include <obs-nix-platform.h>
#include <X11/Xlib.h>
#endif

// A crash says where it happened (module + offset on Windows, a backtrace elsewhere) before the program dies,
// so a rare crash in a check on GitHub can be traced.
#ifdef _WIN32
#include <windows.h>
static void where(void *addr)
{
	HMODULE m = NULL;
	char name[MAX_PATH] = "?";
	if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
			       (LPCSTR)addr, &m) && m)
		GetModuleFileNameA(m, name, sizeof(name));
	const char *base = strrchr(name, '\\');
	fprintf(stderr, "  %s + 0x%llx\n", base ? base + 1 : name, (unsigned long long)((char *)addr - (char *)m));
}
static LONG WINAPI crashed(EXCEPTION_POINTERS *e)
{
	fprintf(stderr, "CRASH: exception 0x%08lx on thread %lu, at:\n", (unsigned long)e->ExceptionRecord->ExceptionCode,
		(unsigned long)GetCurrentThreadId());
	where(e->ExceptionRecord->ExceptionAddress);
	fprintf(stderr, "  called from:\n");
	void *stack[40];
	USHORT n = CaptureStackBackTrace(0, 40, stack, NULL);
	for (USHORT i = 0; i < n; i++)
		where(stack[i]);
	fflush(stderr);
	return EXCEPTION_EXECUTE_HANDLER;
}
static void watch_for_crashes(void)
{
	SetUnhandledExceptionFilter(crashed);
}
#else
#include <execinfo.h>
#include <signal.h>
#include <unistd.h>
static void crashed(int sig)
{
	static const char msg[] = "CRASH: signal, called from:\n";
	void *stack[40];
	if (write(2, msg, sizeof(msg) - 1) < 0)
		_exit(128 + sig);
	backtrace_symbols_fd(stack, backtrace(stack, 40), 2);
	_exit(128 + sig);
}
static void watch_for_crashes(void)
{
	signal(SIGSEGV, crashed);
	signal(SIGBUS, crashed);
	signal(SIGABRT, crashed);
	signal(SIGFPE, crashed);
	signal(SIGILL, crashed);
}
#endif

#if defined(_WIN32)
#define MOD_EXT ".dll"
#define DEF_GRAPHICS "libobs-d3d11"
#elif defined(__APPLE__)
#define MOD_EXT ".plugin"
#define DEF_GRAPHICS "libobs-opengl"
#else
#define MOD_EXT ".so"
#define DEF_GRAPHICS "libobs-opengl"
#endif

static const char *env_or(const char *name, const char *fallback)
{
	const char *v = getenv(name);
	return v && *v ? v : fallback;
}

// opens one of OBS's own modules (image-source, obs-ffmpeg) from CHECK_CORE_BIN / CHECK_CORE_DATA
static bool open_core(const char *name)
{
	struct dstr bin = {0}, data = {0};
#ifdef __APPLE__
	// macOS modules are bundles: the code and the data both live inside <name>.plugin
	const char *dir = env_or("CHECK_CORE_BIN", "/Applications/OBS.app/Contents/PlugIns");
	dstr_printf(&bin, "%s/%s.plugin/Contents/MacOS/%s", dir, name, name);
	dstr_printf(&data, "%s/%s.plugin/Contents/Resources", dir, name);
#else
	dstr_printf(&bin, "%s/%s%s", env_or("CHECK_CORE_BIN", "/usr/lib/obs-modules/core"), name, MOD_EXT);
	dstr_printf(&data, "%s/%s", env_or("CHECK_CORE_DATA", "/usr/share/obs/obs-modules/core"), name);
#endif
	obs_module_t *m = NULL;
	bool ok = obs_open_module(&m, bin.array, data.array) == MODULE_SUCCESS && obs_init_module(m);
	if (!ok)
		fprintf(stderr, "could not load %s\n", bin.array);
	dstr_free(&bin);
	dstr_free(&data);
	return ok;
}

static int fail(const char *what)
{
	fprintf(stderr, "FAIL: %s\n", what);
	// (stop OBS drawing a source put on an audio channel, which would crash as the program ends)
	if (obs_initialized())
		for (uint32_t ch = 1; ch <= 6; ch++)
			obs_set_output_source(ch, NULL);
	return 1;
}

static bool read_back(gs_texrender_t *tr, uint32_t w, uint32_t h, uint8_t **out);

// draws the source once a video frame for `run_ms` (filters that remember need to see it change) and reads
// the last result back as RGBA rows (bfree it). With CHECK_FRAMES set to a folder, every frame is also saved
// there as 0000.rgba, 0001.rgba ... (for making animations).
static bool draw(obs_source_t *src, uint32_t w, uint32_t h, int run_ms, uint8_t **out)
{
	const char *frames = getenv("CHECK_FRAMES");
	int saved = 0;
	obs_enter_graphics();
	gs_texrender_t *tr = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
	obs_leave_graphics();
	for (int t = 0;; t += 33) {
		obs_enter_graphics();
		gs_texrender_reset(tr);
		bool began = gs_texrender_begin(tr, w, h);
		if (began) {
			struct vec4 clear = {0};
			gs_clear(GS_CLEAR_COLOR, &clear, 0.0f, 0);
			gs_ortho(0.0f, (float)w, 0.0f, (float)h, -100.0f, 100.0f);
			obs_source_video_render(src);
			gs_texrender_end(tr);
		}
		obs_leave_graphics();
		if (!began)
			return false;
		if (frames && *frames) {
			uint8_t *px = NULL;
			obs_enter_graphics();
			bool ok = read_back(tr, w, h, &px);
			obs_leave_graphics();
			if (ok) {
				char path[1024];
				snprintf(path, sizeof(path), "%s/%04d.rgba", frames, saved++);
				FILE *f = fopen(path, "wb");
				if (f) {
					fwrite(px, 4, (size_t)w * h, f);
					fclose(f);
				}
				bfree(px);
			}
		}
		if (t >= run_ms)
			break;
		os_sleep_ms(33);
	}
	obs_enter_graphics();
	bool ok = read_back(tr, w, h, out);
	gs_texrender_destroy(tr);
	obs_leave_graphics();
	return ok;
}

// (inside the graphics context)
static bool read_back(gs_texrender_t *tr, uint32_t w, uint32_t h, uint8_t **out)
{
	gs_stagesurf_t *stage = gs_stagesurface_create(w, h, GS_RGBA);
	gs_stage_texture(stage, gs_texrender_get_texture(tr));
	uint8_t *px;
	uint32_t line;
	bool ok = gs_stagesurface_map(stage, &px, &line);
	if (ok) {
		*out = bmalloc((size_t)w * h * 4);
		for (uint32_t y = 0; y < h; y++)
			memcpy(*out + (size_t)y * w * 4, px + (size_t)y * line, (size_t)w * 4);
		gs_stagesurface_unmap(stage);
	}
	gs_stagesurface_destroy(stage);
	return ok;
}

static double mean_diff(const uint8_t *a, const uint8_t *b, uint32_t w, uint32_t h)
{
	double d = 0.0;
	for (size_t i = 0; i < (size_t)w * h * 4; i++)
		d += abs((int)a[i] - (int)b[i]);
	return d / ((double)w * h * 4);
}

static int check_transition(obs_source_t *a, obs_data_t *fs, int video, const char *out_path)
{
	obs_data_t *bs = obs_data_create();
	obs_data_set_string(bs, "file", env_or("CHECK_TRANSITION_TO", ""));
	obs_source_t *b = obs_source_create("image_source", "to", bs, NULL);
	obs_data_release(bs);
	obs_source_t *tr = obs_source_create(env_or("CHECK_TRANSITION", ""), "transition", fs, NULL);
	if (!b || !tr)
		return fail("could not create the second picture or the transition");
	os_sleep_ms(video ? 1500 : 400);
	uint32_t w = obs_source_get_width(a), h = obs_source_get_height(a);
	if (!w || !h || !obs_source_get_width(b))
		return fail("the pictures did not load");
	obs_transition_set_size(tr, w, h);
	obs_transition_set_scale_type(tr, OBS_TRANSITION_SCALE_STRETCH);
	obs_transition_set(tr, a);
	obs_source_inc_showing(tr);
	obs_source_inc_active(tr);
	obs_transition_start(tr, OBS_TRANSITION_MODE_MANUAL, 0, b);
	obs_transition_set_manual_torque(tr, 0.0f, 0.0f);
	obs_transition_set_manual_time(tr, (float)atof(env_or("CHECK_T", "0.5")));
	uint8_t *out = NULL, *pa = NULL, *pb = NULL;
	if (!draw(tr, w, h, 500, &out) || !draw(a, w, h, 0, &pa) || !draw(b, w, h, 0, &pb))
		return fail("reading the results back");
	FILE *f = fopen(out_path, "wb");
	if (f) {
		fwrite(out, 4, (size_t)w * h, f);
		fclose(f);
	}
	double da = mean_diff(out, pa, w, h), db = mean_diff(out, pb, w, h);
	printf("transition: %.1f from the first picture, %.1f from the second (of 255)\n", da, db);
	if (da < 4.0 || db < 4.0)
		return fail("transition: the result is (almost) one of the two pictures");
	printf("OK %ux%u\n", w, h);
	bfree(out);
	bfree(pa);
	bfree(pb);
	obs_source_dec_active(tr);
	obs_source_dec_showing(tr);
	obs_source_release(tr);
	obs_source_release(b);
	obs_source_release(a);
	obs_data_release(fs);
	obs_shutdown();
	return 0;
}

int main(int argc, char **argv)
{
	watch_for_crashes();
	if (argc < 5)
		return fail("usage: render-check plugin.so datadir video out.rgba [json]");
#ifdef __linux__
	Display *dpy = XOpenDisplay(NULL);
	if (!dpy)
		return fail("no X display");
	obs_set_nix_platform(OBS_NIX_PLATFORM_X11_EGL);
	obs_set_nix_platform_display(dpy);
#endif
	if (!obs_startup("en-US", NULL, NULL))
		return fail("obs_startup");
	struct obs_video_info ovi = {
		.graphics_module = env_or("CHECK_GRAPHICS", DEF_GRAPHICS),
		.fps_num = 30, .fps_den = 1,
		.base_width = 1280, .base_height = 720,
		.output_width = 1280, .output_height = 720,
		.output_format = VIDEO_FORMAT_RGBA,
		.gpu_conversion = true,
		.colorspace = VIDEO_CS_709, .range = VIDEO_RANGE_FULL,
		.scale_type = OBS_SCALE_BILINEAR,
	};
	if (obs_reset_video(&ovi) != OBS_VIDEO_SUCCESS)
		return fail("obs_reset_video");
	// audio runs too (nothing is played: there is no output device), so a filter can listen to a source
	struct obs_audio_info oai = {.samples_per_sec = 48000, .speakers = SPEAKERS_STEREO};
	if (!obs_reset_audio(&oai))
		return fail("obs_reset_audio");

	obs_module_t *mod = NULL;
	if (!open_core("image-source"))
		return fail("image-source module");
	if (obs_open_module(&mod, argv[1], argv[2]) != MODULE_SUCCESS || !obs_init_module(mod))
		return fail("the plugin did not load");

	obs_data_t *is = obs_data_create();
	// a video file is played through the media source, which hands frames over the way a camera does
	int video = strstr(argv[3], ".mp4") != NULL || strstr(argv[3], ".webm") != NULL;
	if (video && !open_core("obs-ffmpeg"))
		return fail("obs-ffmpeg module");
	obs_data_set_string(is, video ? "local_file" : "file", argv[3]);
	obs_data_set_bool(is, "is_local_file", true);
	obs_data_set_bool(is, "looping", true);
	const char *own = env_or("CHECK_SOURCE", "");
	obs_source_t *src = *own ? NULL : obs_source_create(video ? "ffmpeg_source" : "image_source", "picture", is, NULL);
	if (*own) {
		obs_data_t *os = argc > 5 ? obs_data_create_from_json(argv[5]) : obs_data_create();
		src = obs_source_create(own, "picture", os, NULL);
		obs_data_release(os);
		if (!src)
			return fail("could not create the source");
	}
	obs_source_t *mover = NULL;
	if (*env_or("CHECK_SECOND", "")) {
		if (!video && !open_core("obs-ffmpeg"))
			return fail("obs-ffmpeg module");
		video = 1;
		obs_data_t *ms = obs_data_create();
		obs_data_set_string(ms, "local_file", env_or("CHECK_SECOND", ""));
		obs_data_set_bool(ms, "is_local_file", true);
		obs_data_set_bool(ms, "looping", true);
		mover = obs_source_create("ffmpeg_source", "mover", ms, NULL);
		obs_data_release(ms);
		if (!mover)
			return fail("could not create the second source");
		// playing, as if in a scene (so a filter listening to its sound hears it)
		obs_source_inc_showing(mover);
		obs_source_inc_active(mover);
		int ch = atoi(env_or("CHECK_SECOND_CHANNEL", "0"));
		if (ch > 0)
			obs_set_output_source((uint32_t)ch, mover);
	}
	obs_data_t *fs = argc > 5 ? obs_data_create_from_json(argv[5]) : obs_data_create();
	if (!fs)
		return fail("bad settings JSON");
	if (*env_or("CHECK_TRANSITION", "")) {
		obs_source_inc_showing(src);
		obs_source_inc_active(src);
		return check_transition(src, fs, video, argv[4]);
	}
	obs_source_t *filters[24] = {0};
	int nf = 0;
	char chain[1024];
	snprintf(chain, sizeof(chain), "%s", env_or("CHECK_CHAIN", "dotimage_filter"));
	for (char *id = *own ? NULL : strtok(chain, ","); id && nf < 24; id = strtok(NULL, ",")) {
		// named after its kind; a second one of a kind gets " 2" (names are one of a kind in OBS's list too)
		char name[300], key[32];
		int same = 1;
		for (int i = 0; i < nf; i++)
			same += strcmp(obs_source_get_unversioned_id(filters[i]), id) == 0;
		if (same > 1)
			snprintf(name, sizeof(name), "%s %d", id, same);
		else
			snprintf(name, sizeof(name), "%s", id);
		// its settings: the JSON given, with CHECK_SET_<place in the chain, from 0> on top
		snprintf(key, sizeof(key), "CHECK_SET_%d", nf);
		obs_data_t *mine = obs_data_create();
		obs_data_apply(mine, fs);
		obs_data_t *extra = *env_or(key, "") ? obs_data_create_from_json(env_or(key, "")) : NULL;
		if (*env_or(key, "") && !extra)
			return fail("bad settings JSON (CHECK_SET_n)");
		if (extra) {
			obs_data_apply(mine, extra);
			obs_data_release(extra);
		}
		filters[nf] = obs_source_create_private(id, name, mine);
		obs_data_release(mine);
		if (!filters[nf])
			return fail("could not create a filter");
		obs_source_filter_add(src, filters[nf++]);
	}
	// CHECK_TICK=<place in the chain>: open that filter's settings as OBS would, and tick every "follow:" box
	// in them (the Trigger's list of filters); CHECK_RENAME=<new name> then renames that filter
	if (*env_or("CHECK_TICK", "")) {
		int at = atoi(env_or("CHECK_TICK", "0"));
		if (at < 0 || at >= nf)
			return fail("CHECK_TICK: no such filter");
		obs_properties_t *props = obs_source_properties(filters[at]);
		obs_data_t *s = obs_source_get_settings(filters[at]);
		int ticked = 0;
		if (!props)
			return fail("CHECK_TICK: the filter has no settings to show");
		obs_properties_apply_settings(props, s);
		obs_property_t *group = obs_properties_get(props, "follow_list");
		obs_properties_t *boxes = group ? obs_property_group_content(group) : NULL;
		for (obs_property_t *p = boxes ? obs_properties_first(boxes) : NULL; p; obs_property_next(&p)) {
			if (strncmp(obs_property_name(p), "follow:", 7) != 0)
				continue;
			obs_data_set_bool(s, obs_property_name(p), true);
			obs_property_modified(p, s);
			ticked++;
		}
		obs_data_release(s);
		obs_properties_destroy(props);
		printf("ticked %d boxes\n", ticked);
		if (!ticked)
			return fail("CHECK_TICK: no boxes to tick");
		if (*env_or("CHECK_RENAME", ""))
			obs_source_set_name(filters[at], env_or("CHECK_RENAME", ""));
	}
	if (!src || (!nf && !*own))
		return fail("could not create the source or the filter");
	// shown, as in a scene (filters hear about it too, and a video plays). Only now, with the filters on: OBS
	// walks a source's filters, unguarded, on the frame it becomes shown, and adding one right then can crash
	// it (obs_source_video_tick; seen about once in 70 runs on Windows).
	obs_source_inc_showing(src);
	obs_source_inc_active(src);
	os_sleep_ms(video ? 1500 : 400); // a few ticks of the video thread
	if (*own) // (given time to hear something)
		os_sleep_ms((uint32_t)atoi(env_or("CHECK_RUN_MS", "0")));

	uint32_t w = obs_source_get_width(src), h = obs_source_get_height(src);
	if (!w || !h)
		return fail("the picture did not load");

	uint8_t *out = NULL;
	if (!draw(src, w, h, atoi(env_or("CHECK_RUN_MS", "0")), &out))
		return fail("reading the result back");
	FILE *f = fopen(argv[4], "wb");
	if (f) {
		fwrite(out, 4, (size_t)w * h, f);
		fclose(f);
	}
	uint64_t seen = 0, lo = 255 * 3, hi = 0;
	for (size_t i = 0; i < (size_t)w * h; i++) {
		const uint8_t *p = out + i * 4;
		uint64_t b = (uint64_t)p[0] + p[1] + p[2];
		seen += p[3] > 0;
		lo = b < lo ? b : lo;
		hi = b > hi ? b : hi;
	}


	const char *expect = env_or("CHECK_EXPECT", "");
	if (strcmp(expect, "empty") == 0) {
		double share = (double)seen / ((double)w * h);
		printf("empty: %.2f%% of the picture shows\n", share * 100.0);
		if (share > 0.001)
			return fail("empty: something shows");
	} else if (!seen || hi - lo < 60) {
		// something must be drawn, and not all one colour
		return fail("the result is empty or flat");
	}
	// motion: most of a still picture with one thing moving must be see-through, but not all of it
	if (strcmp(env_or("CHECK_EXPECT", ""), "motion") == 0) {
		double share = (double)seen / ((double)w * h);
		printf("motion: %.2f%% of the picture shows\n", share * 100.0);
		if (share > 0.5 || share < 0.002)
			return fail("motion: the still parts did not go see-through, or nothing moving showed");
	}
	// changed: the filters must really have done something (a shader that did not load lets the picture through)
	if (strcmp(expect, "changed") == 0 || strcmp(expect, "same") == 0) {
		for (int i = 0; i < nf; i++)
			obs_source_filter_remove(src, filters[i]);
		uint8_t *plain = NULL;
		if (!draw(src, w, h, 0, &plain))
			return fail("reading the plain picture back");
		double diff = 0.0;
		for (size_t i = 0; i < (size_t)w * h * 4; i++)
			diff += abs((int)out[i] - (int)plain[i]);
		diff /= (double)w * h * 4;
		printf("changed: %.1f on average (of 255)\n", diff);
		bfree(plain);
		if (strcmp(expect, "same") == 0) {
			if (diff > 1.0)
				return fail("same: the filters changed the picture");
		} else if (diff < 4.0)
			return fail("changed: the filters left the picture (almost) as it was");
	}
	bfree(out);
	printf("OK %ux%u (brightness range %llu..%llu)\n", w, h, (unsigned long long)lo, (unsigned long long)hi);
	for (uint32_t ch = 1; ch <= 6; ch++)
		obs_set_output_source(ch, NULL);
	obs_source_release(mover);
	obs_source_release(src);
	for (int i = 0; i < nf; i++)
		obs_source_release(filters[i]);
	obs_data_release(is);
	obs_data_release(fs);
	printf("frame time: %.2f ms on average\n", (double)obs_get_average_frame_time_ns() / 1e6);
	obs_shutdown();
	return 0;
}
