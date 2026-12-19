// Dot and Motion for OBS: filters for dots, movement and neon looks, which stack in any order.
// Dot Image redraws a picture as dots; Motion Trail keeps only what moves; Glow, Echo, Outline and Colour Map
// style it (or anything else); Motion Reveal shows a source only where another one moves; Strobe Poses, Heat Map
// Pushable Dots, Flying Dots and Smoke react to movement; Dot Transition is a scene transition.
#include "common.h"

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE("dot-and-motion", "en-US")

MODULE_EXPORT const char *obs_module_name(void)
{
	return "Dot and Motion";
}

MODULE_EXPORT const char *obs_module_description(void)
{
	return "Dot and Motion: filters for dots, movement and neon looks (Dot Image, Motion Trail, Glow, Echo, Outline, Colour Map, Motion Reveal, Strobe Poses, Heat Map, Pushable Dots, Flying Dots, Smoke, Sparks, Sound Pulse, Trigger, Beat Pop, Censor, Talking Avatar, Spiro Patterns, Dot Transition)";
}

bool obs_module_load(void)
{
	obs_register_source(&mt_dot_image);
	obs_register_source(&mt_motion_trail);
	obs_register_source(&mt_glow);
	obs_register_source(&mt_echo);
	obs_register_source(&mt_outline);
	obs_register_source(&mt_colour_map);
	obs_register_source(&mt_reveal);
	obs_register_source(&mt_strobe);
	obs_register_source(&mt_heat);
	obs_register_source(&mt_push);
	obs_register_source(&mt_fly);
	obs_register_source(&mt_smoke);
	obs_register_source(&mt_sparks);
	obs_register_source(&mt_sound);
	obs_register_source(&mt_trigger);
	obs_register_source(&mt_pop);
	obs_register_source(&mt_avatar);
	obs_register_source(&mt_censor);
	obs_register_source(&mt_dot_transition);
	obs_register_source(&mt_spiro);
	blog(LOG_INFO, "[dot-and-motion] Dot and Motion %s loaded (17 filters, 2 sources and a transition)", DAM_VERSION);
	return true;
}
