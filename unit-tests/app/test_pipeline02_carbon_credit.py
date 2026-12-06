"""Pipeline 02: Estimated Carbon Credit.

Input:  water levels over the whole season + paddy area + growing days
Pass:   the program's credit matches a reference answer worked out by hand
        with the chosen standard (IPCC 2019 Refinement, Tier 1)

    CH4 tCO2e = 1.22 x SF_w x 1.00 x days x (rai x 0.16) / 1000 x 28
    credit    = baseline (SF_w 1.00, continuous flooding)
              - project  (SF_w from the sensor data: 0.71 single / 0.55 multiple drainage)

The reference numbers below are typed in, not computed by the test, so the test
checks the program against the hand calculation.
"""

from datetime import date, datetime, timedelta

import pytest

from app.services import ghg

START = date(2025, 6, 1)


def sensor(levels_by_day):
    """Two readings per day (06:00, 18:00) at the given level in cm."""
    out = []
    for i, level in enumerate(levels_by_day):
        day = datetime.combine(START + timedelta(days=i), datetime.min.time())
        out += [{"t": day.replace(hour=6), "level": level}, {"t": day.replace(hour=18), "level": level}]
    return out


def season(*segments):
    """season((20, 5), (8, -10)) -> 20 days at 5 cm then 8 days at -10 cm."""
    return [level for days, level in segments for _ in range(days)]


# (name, days, rai, water levels for every day planting..harvest,
#  expected regime, baseline tCO2e, credit tCO2e)  <- worked out by hand
CASES = [
    # 1.22 x 1.00 x 167 x 2.0 / 1000 x 28 = 11.40944
    ("flooded all season", 167, 12.5, season((168, 5)),
     "continuous", 11.4094, 0.0),
    # 11.40944 x (1 - 0.71) = 3.30874
    ("one drainage to -12 cm", 167, 12.5, season((25, 5), (10, -12), (133, 5)),
     "single", 11.4094, 3.3087),
    # 11.40944 x (1 - 0.55) = 5.13425
    ("two drainages", 167, 12.5, season((25, 5), (10, -12), (25, 4), (10, -8), (98, 5)),
     "multiple", 11.4094, 5.1342),
    # 1.22 x 120 x 1.6 / 1000 x 28 = 6.55872; x 0.45 = 2.95142
    ("120 days, 10 rai, two drainages", 120, 10, season((20, 5), (10, -10), (20, 5), (10, -10), (61, 5)),
     "multiple", 6.5587, 2.9514),
    # drying only to -2 cm (not <= -5 cm) does not count as AWD
    ("shallow drying only", 167, 12.5, season((25, 5), (10, -2), (133, 5)),
     "continuous", 11.4094, 0.0),
]


@pytest.mark.parametrize("name, days, rai, levels, regime, baseline, credit", CASES, ids=[c[0] for c in CASES])
def test_credit_matches_reference(name, days, rai, levels, regime, baseline, credit):
    assert len(levels) == days + 1   # one level per day, planting day to harvest day
    harvest = START + timedelta(days=days)
    result = ghg.estimate(START, harvest, rai, sensor(levels))

    assert result["days"] == days
    assert result["water_regime"] == regime
    assert result["baseline_tco2e"] == pytest.approx(baseline, abs=1e-4)
    assert result["reduction_tco2e"] == pytest.approx(credit, abs=1e-4)
