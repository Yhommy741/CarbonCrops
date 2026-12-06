"""CH4 reduction from AWD, IPCC 2019 Refinement Vol. 4 Ch. 5 (Tier 1).

    CH4 (kg) = EF_c x SF_w x SF_p x days x area_ha
    tCO2e    = CH4 (kg) / 1000 x GWP_CH4

Baseline = continuous flooding (SF_w = 1.00). Project = the water regime the
IoT sensor data actually shows. The AWD phases are detected from the sensor
readings (nobody enters them by hand):

    1. Low-pass filter   the water level is smoothed with a first-order filter
                         (time constant FILTER_TAU_H), so rain, waves and single
                         bad echoes don't flip the state.
    2. Threshold         the smoothed level switches the state with hysteresis:
                         wet -> dry when it drops below DRY_ENTER_CM,
                         dry -> wet only when it rises above WET_ENTER_CM.
    3. Phase duration    each wet/dry stretch becomes a phase with its length.
                         A drying phase counts as a drainage when it lasted at
                         least MIN_DRAINAGE_DAYS and the smoothed level reached
                         DRY_LEVEL_CM. The final drain before harvest is normal
                         practice even in flooded fields, so it doesn't count.

This is an estimate for farmers and verifiers to look at, not a certified
T-VER calculation. Swap in the official methodology values before issuing credits.
"""

import math
from datetime import date, datetime, time, timedelta

METHOD_VERSION = "IPCC-2019-Tier1 v0.3"

EF_C = 1.22  # kg CH4/ha/day, baseline emission factor for South-East Asia (Table 5.11)
SF_W = {  # water regime during cultivation (Table 5.12)
    "continuous": 1.00,
    "single": 0.71,
    "multiple": 0.55,
}
SF_P = 1.00  # pre-season water regime: non-flooded < 180 days (Table 5.13)
GWP_CH4 = 28  # IPCC AR5, the value T-VER uses
RAI_TO_HA = 0.16

# ---- 1. low-pass filter --------------------------------------------------------
FILTER_TAU_H = 12.0  # time constant [h]: a step change is ~63 % through after 12 h

# ---- 2. state thresholds (hysteresis) ------------------------------------------
DRY_ENTER_CM = -2.0  # smoothed level below this: wet -> dry
WET_ENTER_CM = 1.0   # smoothed level above this: dry -> wet

# ---- 3. phase rules --------------------------------------------------------------
DRY_LEVEL_CM = -5.0       # a drainage must reach this far below the soil surface
MIN_DRAINAGE_DAYS = 3.0   # and last at least this long (check against T-VER / IPCC)
FINAL_DRAIN_DAYS = 3      # a drying phase ending this close to harvest is the final drain
MAX_GAP_H = 48            # no reading for longer than this = "no_data" phase


def _smooth(level, previous, hours):
    """One step of a first-order low-pass filter for irregular sampling."""
    alpha = 1.0 - math.exp(-hours / FILTER_TAU_H)
    return previous + alpha * (level - previous)


def _segments(points, window_start, window_end):
    """Filter + hysteresis: consecutive 'wet' / 'dry' / 'gap' segments with times and values."""
    segments = []
    smoothed = state = None
    prev_t = window_start

    def add(seg_state, t, raw=None, filtered=None):
        if segments and segments[-1]["state"] == seg_state and seg_state != "gap":
            seg = segments[-1]
        else:
            seg = {"state": seg_state, "start": t, "last": t, "raw": [], "filtered": []}
            segments.append(seg)
        seg["last"] = t
        if raw is not None:
            seg["raw"].append(raw)
            seg["filtered"].append(filtered)

    for p in points:
        t, level = p["t"], p["level"]
        hours = (t - prev_t).total_seconds() / 3600
        if smoothed is None or hours > MAX_GAP_H:
            if hours > MAX_GAP_H:
                add("gap", prev_t)
                segments[-1]["last"] = t
            smoothed = level  # restart the filter after a gap
            state = "dry" if level < 0 else "wet"
        else:
            smoothed = _smooth(level, smoothed, hours)
            if state == "wet" and smoothed < DRY_ENTER_CM:
                state = "dry"
            elif state == "dry" and smoothed > WET_ENTER_CM:
                state = "wet"
        add(state, t, level, smoothed)
        prev_t = t

    if (window_end - prev_t).total_seconds() / 3600 > MAX_GAP_H:
        add("gap", prev_t)
        segments[-1]["last"] = window_end

    # A phase lasts until the next one starts (no holes in the timeline)
    for seg, nxt in zip(segments, segments[1:]):
        seg["end"] = nxt["start"]
    if segments:
        segments[-1]["end"] = segments[-1]["last"]
    return segments


def detect_phases(series, start_date, end_date=None, today=None):
    """AWD phases of a crop cycle, worked out from the sensor readings."""
    today = today or date.today()
    last_day = end_date or today
    window_start = datetime.combine(start_date, time.min)
    window_end = datetime.combine(last_day + timedelta(days=1), time.min)
    points = sorted(
        (p for p in series if p.get("level") is not None and window_start <= p["t"] < window_end),
        key=lambda p: p["t"],
    )
    if not points:
        return []

    segments = _segments(points, window_start, min(window_end, datetime.combine(today, time.max)))
    phases, seen_dry = [], False
    for i, seg in enumerate(segments):
        days = round((seg["end"] - seg["start"]).total_seconds() / 86400, 1)
        min_level = round(min(seg["filtered"]), 1) if seg["filtered"] else None
        reason = None
        if seg["state"] == "dry":
            near_harvest = end_date is not None and (end_date - seg["end"].date()).days < FINAL_DRAIN_DAYS
            phase_type = "final_drain" if near_harvest else "drying"
            seen_dry = True
            if phase_type == "drying":
                if days < MIN_DRAINAGE_DAYS:
                    reason = "too_short"
                elif min_level is None or min_level > DRY_LEVEL_CM:
                    reason = "too_shallow"
        elif seg["state"] == "wet":
            phase_type = "reflood" if seen_dry else "flooded"
        else:
            phase_type = "no_data"
        ongoing = end_date is None and i == len(segments) - 1
        phases.append(
            {
                "phase_type": phase_type,
                "start_date": seg["start"].date(),
                "end_date": None if ongoing else seg["end"].date(),
                "days": days,
                "readings": len(seg["raw"]),
                "min_level_cm": min_level,  # lowest smoothed level
                "confirmed": phase_type == "drying" and reason is None,
                "reason": reason,  # why a drying phase doesn't count: too_short / too_shallow
            }
        )
    return phases


def water_regime(confirmed_drainages):
    if confirmed_drainages >= 2:
        return "multiple"
    if confirmed_drainages == 1:
        return "single"
    return "continuous"


def to_tco2e(sf_w, days, area_ha):
    return EF_C * sf_w * SF_P * days * area_ha / 1000 * GWP_CH4


def estimate(planting_date, harvest_date, area_rai, series, today=None):
    """CH4 reduction for one crop calendar; harvest_date None = still growing (counts up to today)."""
    today = today or date.today()
    end = harvest_date or today
    days = max((end - planting_date).days, 0)
    area_ha = float(area_rai) * RAI_TO_HA

    phases = detect_phases(series, planting_date, harvest_date, today)
    drying = [p for p in phases if p["phase_type"] == "drying"]
    confirmed = sum(1 for p in drying if p["confirmed"])
    regime = water_regime(confirmed)
    days_with_data = len({p["t"].date() for p in series if planting_date <= p["t"].date() <= end})

    baseline = to_tco2e(SF_W["continuous"], days, area_ha)
    project = to_tco2e(SF_W[regime], days, area_ha)
    return {
        "method_version": METHOD_VERSION,
        "days": days,
        "area_ha": round(area_ha, 4),
        "ef_c": EF_C,
        "gwp_ch4": GWP_CH4,
        "dry_level_cm": DRY_LEVEL_CM,
        "min_drainage_days": MIN_DRAINAGE_DAYS,
        "filter_tau_h": FILTER_TAU_H,
        "water_regime": regime,
        "sf_w": SF_W[regime],
        "phases": phases,
        "drying_phases": drying,
        "confirmed_drainages": confirmed,
        "sensor_coverage_pct": round(100 * days_with_data / (days + 1)) if days >= 0 else 0,
        "baseline_tco2e": round(baseline, 4),
        "project_tco2e": round(project, 4),
        "reduction_tco2e": round(baseline - project, 4),
    }
