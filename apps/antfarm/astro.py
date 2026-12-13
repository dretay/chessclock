"""Where things are in the sky: stars (J2000 catalogue places), the Sun, the Moon and the planets, for a
time and a place, as altitude and azimuth. Accurate to a fraction of a degree, which is a pixel or two
on the screen: plenty for a picture of tonight's sky.

Planets: JPL's Keplerian elements for 1800-2050 (Standish), Earth's from the same table; no light-time
or aberration. The Moon: the main terms of its longitude and latitude (about a degree). Precession since
2000 is left out (a third of a degree by 2026).

    python3 astro.py [LAT LON]       what's up now (a check)
"""
import math

RAD = math.pi / 180
OBLIQUITY = 23.43928 * RAD

# a, e, i, L, long. perihelion, long. ascending node; and their rates per century (JPL, 1800-2050)
PLANETS = {
    "Mercury": ((0.38709927, 0.20563593, 7.00497902, 252.25032350, 77.45779628, 48.33076593),
                (0.00000037, 0.00001906, -0.00594749, 149472.67411175, 0.16047689, -0.12534081)),
    "Venus": ((0.72333566, 0.00677672, 3.39467605, 181.97909950, 131.60246718, 76.67984255),
              (0.00000390, -0.00004107, -0.00078890, 58517.81538729, 0.00268329, -0.27769418)),
    "Earth": ((1.00000261, 0.01671123, -0.00001531, 100.46457166, 102.93768193, 0.0),
              (0.00000562, -0.00004392, -0.01294668, 35999.37244981, 0.32327364, 0.0)),
    "Mars": ((1.52371034, 0.09339410, 1.84969142, -4.55343205, -23.94362959, 49.55953891),
             (0.00001847, 0.00007882, -0.00813131, 19140.30268499, 0.44441088, -0.29257343)),
    "Jupiter": ((5.20288700, 0.04838624, 1.30439695, 34.39644051, 14.72847983, 100.47390909),
                (-0.00011607, -0.00013253, -0.00183714, 3034.74612775, 0.21252668, 0.20469106)),
    "Saturn": ((9.53667594, 0.05386179, 2.48599187, 49.95424423, 92.59887831, 113.66242448),
               (-0.00125060, -0.00050991, 0.00193609, 1222.49362201, -0.41897216, -0.28867794)),
}
NAKED_EYE = ("Mercury", "Venus", "Mars", "Jupiter", "Saturn")


def jd(t):
    """Julian date of a Unix time."""
    return t / 86400.0 + 2440587.5


def lst(t, lon):
    """Local sidereal time, in degrees."""
    d = jd(t) - 2451545.0
    return (280.46061837 + 360.98564736629 * d + lon) % 360


def altaz(ra, dec, lst_deg, lat):
    """(altitude, azimuth) in degrees of a place (ra, dec in degrees); azimuth from north through east."""
    h = (lst_deg - ra) * RAD; dec *= RAD; la = lat * RAD
    sa = math.sin(dec) * math.sin(la) + math.cos(dec) * math.cos(la) * math.cos(h)
    alt = math.asin(max(-1.0, min(1.0, sa)))
    az = math.atan2(-math.sin(h) * math.cos(dec), math.cos(la) * math.sin(dec) - math.sin(la) * math.cos(dec) * math.cos(h))
    return alt / RAD, (az / RAD) % 360


class Sky:
    """altaz for many places at one time and place, quickly (the trig of the place done once)."""
    def __init__(self, t, lat, lon):
        self.t, self.lat, self.lon = t, lat, lon
        self.lst = lst(t, lon)
        self.sl, self.cl = math.sin(lat * RAD), math.cos(lat * RAD)

    def altaz(self, ra, dec):
        h = (self.lst - ra) * RAD; dr = dec * RAD
        sd, cd, ch = math.sin(dr), math.cos(dr), math.cos(h)
        sa = sd * self.sl + cd * self.cl * ch
        alt = math.asin(max(-1.0, min(1.0, sa)))
        az = math.atan2(-math.sin(h) * cd, self.cl * sd - self.sl * cd * ch)
        return alt / RAD, (az / RAD) % 360


def _helio(name, T):
    """A planet's heliocentric ecliptic x, y, z (AU) at T Julian centuries from J2000."""
    el, rate = PLANETS[name]
    a, e, i, L, wbar, node = (el[k] + rate[k] * T for k in range(6))
    M = (L - wbar) % 360
    w = wbar - node
    Mr = M * RAD
    E = Mr + e * math.sin(Mr)
    for _ in range(6):
        E -= (E - e * math.sin(E) - Mr) / (1 - e * math.cos(E))
    xp, yp = a * (math.cos(E) - e), a * math.sqrt(1 - e * e) * math.sin(E)
    w, node, i = w * RAD, node * RAD, i * RAD
    cw, sw, cn, sn, ci, si = math.cos(w), math.sin(w), math.cos(node), math.sin(node), math.cos(i), math.sin(i)
    x = (cw * cn - sw * sn * ci) * xp + (-sw * cn - cw * sn * ci) * yp
    y = (cw * sn + sw * cn * ci) * xp + (-sw * sn + cw * cn * ci) * yp
    z = (sw * si) * xp + (cw * si) * yp
    return x, y, z


def _ecl_to_radec(x, y, z):
    ye = y * math.cos(OBLIQUITY) - z * math.sin(OBLIQUITY)
    ze = y * math.sin(OBLIQUITY) + z * math.cos(OBLIQUITY)
    ra = math.atan2(ye, x) / RAD % 360
    dec = math.atan2(ze, math.hypot(x, ye)) / RAD
    return ra, dec


def planet(name, t):
    """(ra, dec, distance AU) of a planet seen from Earth."""
    T = (jd(t) - 2451545.0) / 36525
    ex, ey, ez = _helio("Earth", T)
    px, py, pz = _helio(name, T)
    x, y, z = px - ex, py - ey, pz - ez
    ra, dec = _ecl_to_radec(x, y, z)
    return ra, dec, math.sqrt(x * x + y * y + z * z)


def sun(t):
    """(ra, dec, ecliptic longitude) of the Sun."""
    T = (jd(t) - 2451545.0) / 36525
    ex, ey, ez = _helio("Earth", T)
    ra, dec = _ecl_to_radec(-ex, -ey, -ez)
    return ra, dec, math.atan2(-ey, -ex) / RAD % 360


def moon(t):
    """(ra, dec, ecliptic longitude) of the Moon (its main terms: about a degree)."""
    d = jd(t) - 2451545.0
    L = 218.316 + 13.176396 * d
    M = (134.963 + 13.064993 * d) * RAD
    F = (93.272 + 13.229350 * d) * RAD
    D = (297.850 + 12.190749 * d) * RAD
    Ms = (357.529 + 0.98560028 * d) * RAD
    lon = L + 6.289 * math.sin(M) + 1.274 * math.sin(2 * D - M) + 0.658 * math.sin(2 * D) + 0.214 * math.sin(2 * M) \
        - 0.186 * math.sin(Ms) - 0.114 * math.sin(2 * F)
    lat = 5.128 * math.sin(F) + 0.281 * math.sin(M + F) + 0.278 * math.sin(M - F) + 0.173 * math.sin(2 * D - F)
    lr, br = lon * RAD, lat * RAD
    x, y, z = math.cos(br) * math.cos(lr), math.cos(br) * math.sin(lr), math.sin(br)
    ra, dec = _ecl_to_radec(x, y, z)
    return ra, dec, lon % 360


def moon_phase(t):
    """(lit fraction 0..1, waxing?, age in days 0..29.5) of the Moon."""
    _, _, ls = sun(t); _, _, lm = moon(t)
    el = (lm - ls) % 360
    return (1 - math.cos(el * RAD)) / 2, el < 180, el / 360 * 29.530589


def phase_name(frac, waxing):
    if frac < 0.03: return "New Moon"
    if frac > 0.97: return "Full Moon"
    if 0.4 < frac < 0.6: return "First quarter" if waxing else "Last quarter"
    if frac < 0.5: return "Waxing crescent" if waxing else "Waning crescent"
    return "Waxing gibbous" if waxing else "Waning gibbous"


def planet_mag(name, t):
    """About how bright a planet looks (magnitude; lower is brighter): for which to call out."""
    T = (jd(t) - 2451545.0) / 36525
    px, py, pz = _helio(name, T); ex, ey, ez = _helio("Earth", T)
    r = math.sqrt(px * px + py * py + pz * pz)
    dx, dy, dz = px - ex, py - ey, pz - ez
    delta = math.sqrt(dx * dx + dy * dy + dz * dz)
    H = {"Mercury": -0.6, "Venus": -4.4, "Mars": -1.5, "Jupiter": -9.4, "Saturn": -8.9}[name]
    return H + 5 * math.log10(r * delta)


def compass(az):
    """The direction of an azimuth, in words."""
    return ("north", "northeast", "east", "southeast", "south", "southwest", "west", "northwest")[int((az + 22.5) % 360 // 45)]


def height_words(alt):
    if alt > 70: return "almost straight up"
    if alt > 45: return "high up"
    if alt > 20: return "halfway up"
    return "low down"


def sun_down_at(t, lat, lon, alt=-6.0):
    """The next time after t that the Sun is below alt (civil dusk at -6): searched in 5-minute steps
    (None if it doesn't happen in a day: the far north in summer)."""
    for k in range(0, 24 * 12 + 1):
        tt = t + k * 300
        ra, dec, _ = sun(tt)
        if altaz(ra, dec, lst(tt, lon), lat)[0] < alt: return tt
    return None


if __name__ == "__main__":
    import sys, time
    lat, lon = (float(sys.argv[1]), float(sys.argv[2])) if len(sys.argv) > 2 else (40.71, -74.0)
    t = time.time(); s = Sky(t, lat, lon)
    ra, dec, _ = sun(t); print("Sun     alt %6.1f az %6.1f" % s.altaz(ra, dec))
    ra, dec, _ = moon(t); f, wax, age = moon_phase(t)
    print("Moon    alt %6.1f az %6.1f  %s (%.0f%% lit)" % (s.altaz(ra, dec) + (phase_name(f, wax), f * 100)))
    for p in NAKED_EYE:
        ra, dec, dist = planet(p, t)
        print("%-7s alt %6.1f az %6.1f  mag %.1f" % ((p,) + s.altaz(ra, dec) + (planet_mag(p, t),)))
