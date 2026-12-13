/**
 * BrakeBox Forensic Anomaly Scorer (On-Device, Zero External Dependencies)
 *
 * Scores 100 Hz ADAS / vehicle-dynamics samples for:
 *  1. Hydraulic brake-pressure vs. longitudinal deceleration plausibility fault
 *     (e.g., high line pressure >= 80 bar with near-zero deceleration).
 *  2. Near-miss / emergency AEB intervention severity.
 *  3. Online z-score deviation against learned normal cruise baseline (Welford).
 */
export class BrakeBoxScorer {
  constructor() {
    this.n = 0;
    this.meanAccel = 0;
    this.m2Accel = 0;
    this.meanLat = 0;
    this.m2Lat = 0;
  }

  _updateStat(val, mean, m2, n) {
    const delta = val - mean;
    const nextMean = mean + delta / n;
    const nextM2 = m2 + delta * (val - nextMean);
    return [nextMean, nextM2];
  }

  /**
   * Score one sample (or learn baseline when in normal cruise).
   * @param {object} s
   * @returns {{score:number, severity:string, label:string, reason:string}}
   */
  scoreSample(s) {
    const accel = (s.accel_long_mmps2 || 0) / 1000;   // m/s^2
    const lat = Math.abs((s.accel_lat_mmps2 || 0) / 1000);
    const brakeBar = (s.brake_bar_x10 || 0) / 10;
    const speedKmh = ((s.speed_cmps || 0) / 100) * 3.6;
    const aeb = s.aeb_state || 0;

    // 1. UN R160 Impact Pulse
    if (accel <= -8.0 || ((s.flags || 0) & 1)) {
      return {
        score: 1.0,
        severity: 'critical',
        label: 'UN R160 Impact Trigger',
        reason: `Severe deceleration ${accel.toFixed(2)} m/s^2 at ${speedKmh.toFixed(1)} km/h — EDR freeze-frame sealed.`
      };
    }

    // 2. Brake-Pressure vs. Deceleration Plausibility Fault
    if (brakeBar >= 80 && speedKmh >= 15 && accel > -1.5) {
      return {
        score: 0.94,
        severity: 'high',
        label: 'Brake Plausibility Fault',
        reason: `Hydraulic pressure ${brakeBar.toFixed(0)} bar while deceleration is only ${accel.toFixed(2)} m/s^2 at ${speedKmh.toFixed(1)} km/h.`
      };
    }

    // 3. Emergency AEB Near-Miss
    if (aeb >= 2 && accel <= -4.5) {
      return {
        score: 0.78,
        severity: 'warn',
        label: 'AEB Near-Miss Intervention',
        reason: `Full/partial AEB active (${brakeBar.toFixed(0)} bar, ${accel.toFixed(2)} m/s^2) — collision avoided.`
      };
    }

    // 4. Online Welford baseline for normal driving
    if (this.n < 200 || (Math.abs(accel) < 2.5 && brakeBar < 40 && aeb === 0)) {
      this.n += 1;
      [this.meanAccel, this.m2Accel] = this._updateStat(accel, this.meanAccel, this.m2Accel, this.n);
      [this.meanLat, this.m2Lat] = this._updateStat(lat, this.meanLat, this.m2Lat, this.n);
    }

    const stdAccel = this.n > 10 ? Math.max(0.35, Math.sqrt(this.m2Accel / (this.n - 1))) : 0.6;
    const z = Math.abs((accel - this.meanAccel) / stdAccel);
    const normScore = Math.min(0.65, z / 10);
    if (z >= 4.0) {
      return {
        score: Number(normScore.toFixed(2)),
        severity: 'warn',
        label: 'Longitudinal Dynamics Outlier',
        reason: `Acceleration ${accel.toFixed(2)} m/s^2 is ${z.toFixed(1)} sigma from learned cruise baseline.`
      };
    }

    return {
      score: Number(normScore.toFixed(2)),
      severity: 'normal',
      label: 'Nominal Cruise',
      reason: `Within learned dynamics envelope (${speedKmh.toFixed(1)} km/h, ${accel.toFixed(2)} m/s^2).`
    };
  }
}
