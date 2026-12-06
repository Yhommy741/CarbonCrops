from datetime import date, datetime, timedelta

from app.services import ghg

START = date(2025, 6, 1)
HARVEST = date(2025, 11, 15)  # 167 days after START
AREA_RAI = 12.5  # 2 ha


def sensor(levels_by_day, start=START):
    """One reading at 06:00 and 18:00 per day; None = sensor offline that day."""
    out = []
    for i, level in enumerate(levels_by_day):
        if level is None:
            continue
        day = datetime.combine(start + timedelta(days=i), datetime.min.time())
        out += [{"t": day.replace(hour=6), "level": level}, {"t": day.replace(hour=18), "level": level}]
    return out


def season(*segments):
    """season((20, 5), (8, -10)) -> 20 days at 5 cm then 8 days at -10 cm."""
    return [level for days, level in segments for _ in range(days)]


def types(phases):
    return [p["phase_type"] for p in phases]


def test_baseline_matches_ipcc_formula():
    result = ghg.estimate(START, HARVEST, AREA_RAI, [])
    expected = 1.22 * 1.0 * 1.0 * 167 * 2.0 / 1000 * 28
    assert result["baseline_tco2e"] == round(expected, 4)
    assert result["water_regime"] == "continuous"
    assert result["reduction_tco2e"] == 0
    assert result["sensor_coverage_pct"] == 0


def test_detects_awd_phases_from_sensor_data():
    levels = season((25, 5), (10, -12), (25, 4), (10, -8), (85, 5), (13, -20))  # 168 days
    phases = ghg.detect_phases(sensor(levels), START, HARVEST)
    assert types(phases) == ["flooded", "drying", "reflood", "drying", "reflood", "final_drain"]
    assert phases[1]["start_date"] == date(2025, 6, 26)
    assert phases[1]["min_level_cm"] == -12.0

    result = ghg.estimate(START, HARVEST, AREA_RAI, sensor(levels))
    assert result["confirmed_drainages"] == 2
    assert result["water_regime"] == "multiple"
    assert result["project_tco2e"] < result["baseline_tco2e"]


def test_shallow_drying_does_not_count():
    levels = season((25, 5), (10, -4), (133, 5))  # dry, but never reaches -5 cm
    result = ghg.estimate(START, HARVEST, AREA_RAI, sensor(levels))
    assert [(p["confirmed"], p["reason"]) for p in result["drying_phases"]] == [(False, "too_shallow")]
    assert result["water_regime"] == "continuous"


def test_level_inside_the_threshold_band_stays_flooded():
    # -2 cm never goes below DRY_ENTER_CM after smoothing: no state change at all
    levels = season((25, 5), (10, -2), (133, 5))
    assert types(ghg.detect_phases(sensor(levels), START, HARVEST)) == ["flooded"]


def test_short_drainage_does_not_count():
    levels = season((25, 5), (2, -12), (141, 5))  # deep enough, only 2 days
    result = ghg.estimate(START, HARVEST, AREA_RAI, sensor(levels))
    drying = result["drying_phases"]
    assert len(drying) == 1 and drying[0]["days"] < ghg.MIN_DRAINAGE_DAYS
    assert drying[0]["reason"] == "too_short"
    assert result["water_regime"] == "continuous"


def test_phase_duration_is_measured():
    levels = season((25, 5), (10, -12), (133, 5))
    drying = ghg.detect_phases(sensor(levels), START, HARVEST)[1]
    # the low-pass filter delays the switch by up to one reading (12 h here)
    assert 9.5 <= drying["days"] <= 10.5
    assert drying["confirmed"] and drying["reason"] is None


def test_low_pass_ignores_a_bad_echo_in_dense_data():
    # real node: one reading every 10 min. One -30 cm spike in a flooded field
    t0 = datetime(2025, 6, 1)
    series = [{"t": t0 + timedelta(minutes=10 * i), "level": 5.0} for i in range(24 * 6 * 20)]
    series[1000]["level"] = -30.0
    phases = ghg.detect_phases(series, START, START + timedelta(days=19))
    assert types(phases) == ["flooded"]


def test_hysteresis_rain_during_drying_does_not_split_it():
    # dry at -10 cm, then half a day of rain at +3 cm: smoothed level stays below +1 cm
    t0 = datetime(2025, 6, 1)
    levels = [5.0] * (24 * 5) + [-10.0] * (24 * 5) + [3.0] * 12 + [-10.0] * (24 * 5) + [5.0] * (24 * 5)
    series = [{"t": t0 + timedelta(hours=i), "level": lv} for i, lv in enumerate(levels)]
    phases = ghg.detect_phases(series, START, START + timedelta(days=20))   # data covers 20.5 days
    assert types(phases) == ["flooded", "drying", "reflood"]


def test_final_drain_alone_is_continuous_flooding():
    levels = season((155, 5), (13, -20))
    result = ghg.estimate(START, HARVEST, AREA_RAI, sensor(levels))
    assert types(result["phases"]) == ["flooded", "final_drain"]
    assert result["water_regime"] == "continuous"


def test_long_sensor_gap_is_shown_and_short_one_is_bridged():
    # 10-day outage: whatever happened then can't be proven
    levels = season((25, 5), (10, -12), (25, 4)) + [None] * 10 + season((98, 5))
    phases = ghg.detect_phases(sensor(levels), START, HARVEST)
    assert "no_data" in types(phases)
    assert ghg.estimate(START, HARVEST, AREA_RAI, sensor(levels))["water_regime"] == "single"

    # 1-day outage in the middle of a drying period doesn't split it into two drainages
    levels = season((25, 5), (4, -10)) + [None] + season((5, -12), (133, 5))
    phases = ghg.detect_phases(sensor(levels), START, HARVEST)
    assert types(phases) == ["flooded", "drying", "reflood"]


def test_one_day_rain_blip_is_ignored():
    levels = season((25, 5), (4, -10), (1, 2), (5, -12), (133, 5))
    assert types(ghg.detect_phases(sensor(levels), START, HARVEST)) == ["flooded", "drying", "reflood"]


def test_unharvested_calendar_runs_until_today_and_last_phase_is_ongoing():
    levels = season((5, 5), (6, -7))
    result = ghg.estimate(START, None, AREA_RAI, sensor(levels), today=date(2025, 6, 11))
    assert result["days"] == 10
    assert result["phases"][-1]["phase_type"] == "drying"
    assert result["phases"][-1]["end_date"] is None
