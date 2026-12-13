import assert from 'node:assert/strict';
import { BrakeBoxScorer } from '../web/scorer.js';

const scorer = new BrakeBoxScorer();

// 1. Train on 100 nominal cruise samples
for (let i = 0; i < 100; i++) {
  const res = scorer.scoreSample({
    speed_cmps: 2000,
    accel_long_mmps2: (i % 2 === 0 ? 120 : -120),
    accel_lat_mmps2: 100,
    brake_bar_x10: 0,
    aeb_state: 0,
    flags: 0
  });
  assert.equal(res.severity, 'normal');
}

// 2. Verify AEB near-miss detection
const aeb = scorer.scoreSample({
  speed_cmps: 1700,
  accel_long_mmps2: -6500,
  accel_lat_mmps2: 200,
  brake_bar_x10: 1150,
  aeb_state: 3,
  flags: 0
});
assert.equal(aeb.severity, 'warn');
assert.equal(aeb.label, 'AEB Near-Miss Intervention');

// 3. Verify brake-pressure vs. deceleration plausibility fault
const fault = scorer.scoreSample({
  speed_cmps: 1950,
  accel_long_mmps2: -200,
  accel_lat_mmps2: 50,
  brake_bar_x10: 1250,
  aeb_state: 2,
  flags: 2
});
assert.equal(fault.severity, 'high');
assert.equal(fault.label, 'Brake Plausibility Fault');

// 4. Verify UN R160 impact detection
const impact = scorer.scoreSample({
  speed_cmps: 1600,
  accel_long_mmps2: -14500,
  accel_lat_mmps2: -4200,
  brake_bar_x10: 1600,
  aeb_state: 3,
  flags: 1
});
assert.equal(impact.severity, 'critical');
assert.equal(impact.label, 'UN R160 Impact Trigger');

console.log('PASS: all BrakeBox Forensic Scorer tests passed (cruise, AEB near-miss, brake plausibility fault, UN R160 impact)');
