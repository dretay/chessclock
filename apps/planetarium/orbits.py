"""Where the planets are round the Sun: JPL's Keplerian elements for 1800-2050 (Standish; Earth's is the
Earth-Moon barycentre's), good to a fraction of a degree, plenty for a picture; a comet (Encke's: it goes
round every 3.3 years) from its orbit and the day it was last closest to the Sun.

Positions are heliocentric ecliptic x, y, z in AU (x towards the March equinox), at T Julian centuries
from J2000.0 (T_of(unix time)).
"""
import math

RAD = math.pi / 180

# a (AU), e, i, L, long. of perihelion, long. of ascending node (degrees); and their rates per century
ELEMENTS = {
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
    "Uranus": ((19.18916464, 0.04725744, 0.77263783, 313.23810451, 170.95427630, 74.01692503),
               (-0.00196176, -0.00004397, -0.00242939, 428.48202785, 0.40805281, 0.04240589)),
    "Neptune": ((30.06992276, 0.00859048, 1.77004347, -55.12002969, 44.96476227, 131.78422574),
                (0.00026291, 0.00005105, 0.00035372, 218.45945325, -0.32241464, -0.00508664)),
    "Pluto": ((39.48211675, 0.24882730, 17.14001206, 238.92903833, 224.06891629, 110.30393684),
              (-0.00031596, 0.00005170, 0.00004818, 145.20780515, -0.04062942, -0.01183482)),
}


def _comet(a, e, i, node, argp, perihelion_jd):
    """A comet's elements in the planets' form, from its orbit and when it was last closest to the Sun."""
    days = 365.25 * a ** 1.5; n = 360.0 / days; wbar = node + argp
    return (a, e, i, wbar + n * (2451545.0 - perihelion_jd), wbar, node), (0.0, 0.0, 0.0, n * 36525, 0.0, 0.0)


ELEMENTS["Encke"] = _comet(2.2148, 0.8471, 11.35, 334.2, 187.1, 2460240.5)      # (closest to the Sun 22 Oct 2023)


def T_of(unix):
    """Julian centuries from J2000.0 at a Unix time."""
    return (unix / 86400.0 + 2440587.5 - 2451545.0) / 36525.0


def elements(name, T):
    el, rate = ELEMENTS[name]
    return [el[k] + rate[k] * T for k in range(6)]


def _place(xp, yp, w, node, i):
    cw, sw, cn, sn, ci, si = math.cos(w), math.sin(w), math.cos(node), math.sin(node), math.cos(i), math.sin(i)
    x = (cw * cn - sw * sn * ci) * xp + (-sw * cn - cw * sn * ci) * yp
    y = (cw * sn + sw * cn * ci) * xp + (-sw * sn + cw * cn * ci) * yp
    z = (sw * si) * xp + (cw * si) * yp
    return x, y, z


def helio(name, T):
    """(x, y, z) in AU of a planet or the comet, round the Sun."""
    a, e, i, L, wbar, node = elements(name, T)
    M = ((L - wbar) % 360) * RAD
    E = M + e * math.sin(M) * (1.0 + e * math.cos(M))
    for _ in range(12 if e > 0.5 else 6):
        E -= (E - e * math.sin(E) - M) / (1 - e * math.cos(E))
    xp, yp = a * (math.cos(E) - e), a * math.sqrt(1 - e * e) * math.sin(E)
    return _place(xp, yp, (wbar - node) * RAD, node * RAD, i * RAD)


def path(name, T, n=240):
    """The whole orbit, n points round it (spaced evenly in its eccentric anomaly: close together where it's
    tight round the Sun, as a comet's is)."""
    a, e, i, L, wbar, node = elements(name, T)
    w, nd, inc = (wbar - node) * RAD, node * RAD, i * RAD
    b = a * math.sqrt(1 - e * e)
    out = []
    for k in range(n + 1):
        E = 2 * math.pi * k / n
        out.append(_place(a * (math.cos(E) - e), b * math.sin(E), w, nd, inc))
    return out


def period_years(name):
    return ELEMENTS[name][0][0] ** 1.5
