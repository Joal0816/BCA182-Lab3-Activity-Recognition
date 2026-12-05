import { describe, expect, it } from "vitest";
import { FEATURE_NAMES, extractFeatures, type Sample } from "../lib/features.js";
import { MODEL_VERSION, classifyWindow } from "../lib/model.js";

function windowOf(value: number): Sample[] {
  return Array.from({ length: 10 }, () => ({
    ax: value,
    ay: value,
    az: value,
    gx: value,
    gy: value,
    gz: value
  }));
}

describe("feature contract", () => {
  it("keeps the deployed 29-feature order", () => {
    expect(FEATURE_NAMES).toHaveLength(29);
    expect(extractFeatures(windowOf(0.5))).toHaveLength(FEATURE_NAMES.length);
  });

  it("computes finite statistics for a constant window", () => {
    const features = extractFeatures(windowOf(0.5));
    expect(features.every(Number.isFinite)).toBe(true);
    expect(features[0]).toBeCloseTo(0.5);
    expect(features[1]).toBeCloseTo(0);
    expect(features[12]).toBeCloseTo(Math.sqrt(0.75));
  });
});

describe("classifier contract", () => {
  it("returns a bounded binary prediction", () => {
    const prediction = classifyWindow(windowOf(0.5));
    expect(["walk", "run"]).toContain(prediction.activity);
    expect(prediction.confidence).toBeGreaterThanOrEqual(0.5);
    expect(prediction.confidence).toBeLessThanOrEqual(1);
    expect(prediction.prob_walk + prediction.prob_run).toBeCloseTo(1, 3);
    expect(prediction.model_version).toBe(MODEL_VERSION);
  });
});
