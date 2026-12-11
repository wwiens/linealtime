// Sunrise, sunset and the moon's age, worked out from the date and the
// chosen time zone's city: close enough for a clock face (a minute or two).
#include "ui.h"
#include <math.h>
#include <time.h>

static const double pi = 3.14159265358979;

// Local time minus UTC, in minutes, right now.
int sky_utc_offset(void)
{
    time_t t = time(NULL);
    struct tm l, g;
    localtime_r(&t, &l);
    gmtime_r(&t, &g);
    int d = l.tm_yday - g.tm_yday;
    if (d > 1) d = -1;  // across new year
    if (d < -1) d = 1;
    return d * 1440 + (l.tm_hour - g.tm_hour) * 60 + (l.tm_min - g.tm_min);
}

bool sky_sun_times(int *rise, int *set)
{
    const tz_zone_t *z = &tz_zones[tz_current()];
    return sky_sun_times_at(z->lat, z->lon, sky_utc_offset(), rise, set);
}

bool sky_sun_times_at(float lat_deg, float lon_deg, int offset, int *rise, int *set)
{
    int yday;
    *rise = 6 * 60 + 30;
    *set = 18 * 60 + 30;
    if (!clock_date(NULL, NULL, NULL, &yday)) return false;
    // NOAA's approximation: the equation of time and the sun's declination.
    double g = 2 * pi / 365 * yday;
    double eqt = 229.18 * (0.000075 + 0.001868 * cos(g) - 0.032077 * sin(g) - 0.014615 * cos(2 * g) -
                           0.040849 * sin(2 * g));
    double decl = 0.006918 - 0.399912 * cos(g) + 0.070257 * sin(g) - 0.006758 * cos(2 * g) +
                  0.000907 * sin(2 * g) - 0.002697 * cos(3 * g) + 0.00148 * sin(3 * g);
    double lat = lat_deg * pi / 180;
    double c = cos(90.833 * pi / 180) / (cos(lat) * cos(decl)) - tan(lat) * tan(decl);
    if (c >= 1) {  // the sun stays down
        *rise = *set = 720;
        return true;
    }
    if (c <= -1) {  // the sun stays up
        *rise = 0;
        *set = 1440;
        return true;
    }
    double ha = acos(c) * 180 / pi;
    int noon = (int)lround(720 - 4 * lon_deg - eqt) + offset;
    *rise = ((noon - (int)lround(4 * ha)) % 1440 + 1440) % 1440;
    *set = ((noon + (int)lround(4 * ha)) % 1440 + 1440) % 1440;
    return true;
}

bool sky_moon_age(double *age)
{
    if (!clock_date(NULL, NULL, NULL, NULL)) return false;
    const double month = 29.530588853;
    double days = (double)(time(NULL) - 947182440) / 86400;  // a new moon: 6 Jan 2000, 18:14 UTC
    *age = fmod(fmod(days, month) + month, month);
    return true;
}

bool sky_southern(void)
{
    return tz_zones[tz_current()].lat < 0;
}
