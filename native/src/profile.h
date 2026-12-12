#ifndef STRAHD_PROFILE_H
#define STRAHD_PROFILE_H

#include <stdbool.h>

typedef enum { PROFILE_ENHANCED, PROFILE_CLASSIC } ExperienceProfile;
enum { CLASSIC_W = 320, CLASSIC_H = 400, CLASSIC_DISPLAY_H = 240 };

const char *profile_name(ExperienceProfile profile);
ExperienceProfile profile_read(const char *settings, const char *original);
bool profile_write(const char *settings, const char *original, ExperienceProfile profile);

#endif
