import json
import tempfile
import unittest
from pathlib import Path
from typing import Any

try:
    import numpy as np
except ImportError:
    raise SystemExit(77)

from experiment import analyze, effective_rank, fit_linear_dynamics, load, predict_dynamics, ridge, representation_stats, prediction_loss_gradients
from task_cases import fixtures, verify
from functional import summarize, require_sideband_binding
from conditioning import fit_candidates, fresh_cases
from sensitivity import fit_nonnegative_scale, prediction_error, project_error, rms_perturbation, stable_intervals, rank_correlation, fit_nonnegative_l1
from scale_study import fixtures as scale_fixtures, select as select_scales, validate_scales, energy_arrays
from sensitivity_study import cases as sensitivity_cases, summarize as summarize_sensitivity, verify_case
from calibration_cases import fixtures as calibration_fixtures, verify as verify_calibration
from test_functional_condensation_math import MetricLearning
from test_pareto import ParetoTests, RepresentationEvaluationTests
from test_balanced_measurement import BalancedBasisTests, BalancedControlTests
from test_refactor_contracts import RefactorContracts
from test_continual import ContinualTests
from test_learning_material import LearningMaterialTests
from test_material_training import MaterialTrainingTests
from test_material_downstream import MaterialDownstreamTests
from test_contract_learning import ContractStudyTests
from test_positive_state import PositiveStateTests
from test_contrast_state import ContrastStateTests
from test_growth import GrowthTests
from test_growth_selection import GrowthSelectionTests
from test_repair_stream import RepairStreamTests
from test_source_audit import SourceAuditTests
from test_stream_evaluation import StreamEvaluationTests
from test_repair_learning import RepairLearningTests


class ExperimentTests(unittest.TestCase):
    def test_independent_calibration_partitions_are_disjoint_and_balanced(self):
        partitions = calibration_fixtures()
        prompts = []
        for role, rows in partitions.items():
            self.assertEqual(sum(verify_calibration(r) for r in rows), len(rows) // 2)
            prompts += [r["text"].split("\nA:")[0] for r in rows]
            if role in ("train", "evaluation", "condensation_final"):
                for kind in {r["task"]["kind"] for r in rows}:
                    labels = [verify_calibration(r) for r in rows if r["task"]["kind"] == kind]
                    self.assertEqual(sorted(labels), [0, 1])
        self.assertEqual(len(prompts), len(set(prompts)))
        self.assertEqual(len(partitions["calibration"]), 24)

    def test_ridge_generalizes_known_linear_map(self):
        rng = np.random.default_rng(42)
        for n, d in ((80, 5), (5, 80)):
            x = rng.normal(size=(n, d))
            target = rng.normal(size=(d, 3))
            fitted = ridge(x, x @ target, penalty=1e-8)
            np.testing.assert_allclose(x @ fitted, x @ target, atol=1e-6)
        x = rng.normal(size=(100, 5))
        y = x @ target[:5]
        fitted = ridge(x[:70], y[:70], penalty=1e-8)
        np.testing.assert_allclose(x[70:] @ fitted, y[70:], atol=1e-6)

    def test_rank_detects_collapse(self):
        self.assertEqual(effective_rank([0, 0]), 0)
        self.assertAlmostEqual(effective_rank([2, 0]), 1)
        self.assertAlmostEqual(effective_rank([1, 1, 1]), 3)
        z = np.random.default_rng(42).normal(size=(50, 4))
        self.assertGreater(representation_stats(z)["effective_rank"], 3)
        self.assertEqual(representation_stats(z @ np.zeros((4, 4)))["effective_rank"], 0)
        self.assertEqual(representation_stats(np.ones((50, 4)))["mean_coordinate_variance"], 0)

    def test_low_rank_prediction_and_training_only_fits(self):
        rng = np.random.default_rng(7)
        rows = []
        transform = rng.normal(size=(8, 2)) @ rng.normal(size=(2, 8))
        for i in range(100):
            x = rng.normal(size=8)
            y = x @ transform
            rows.append({"before": x, "delta": y, "scenario": f"s-{i}",
                         "position": 0, "split": "train" if i < 70 else "evaluation"})
        metrics, artifacts = analyze(rows, [2, 128], [11])
        scores = metrics["experiments"][0]["splits"]["evaluation"]
        self.assertLess(scores["linear_regression"]["token_mse"], 1e-4)
        self.assertLess(scores["linear_jepa_inspired"]["token_mse"], scores["zero"]["token_mse"])
        self.assertEqual(metrics["skipped_dimensions"], [128])
        altered = [dict(r, delta=r["delta"] * 10) if r["split"] == "evaluation" else r for r in rows]
        _, second = analyze(altered, [2], [11])
        self.assertEqual(artifacts, second)

    def test_loader_rejects_leakage_and_incomplete_capture(self):
        records = [
            self.manifest(),
            {"kind": "logits", "scenario": "same", "split": "train", "position": 0, "values": [1]},
            {"kind": "logits", "scenario": "same", "split": "evaluation", "position": 1, "values": [1]},
            {"kind": "completion", "scenarios": 1},
        ]
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "capture.jsonl"
            path.write_text("\n".join(json.dumps(r) for r in records))
            with self.assertRaisesRegex(ValueError, "leakage"):
                load(path)
            path.write_text("\n".join(json.dumps(r) for r in records[:2]))
            with self.assertRaisesRegex(ValueError, "incomplete"):
                load(path)

    @staticmethod
    def manifest():
        return {"kind": "manifest", "schema": "alc-observations.v1", "reference_execution": True,
                "layout": "qwen2-qwen3-single-token-reference.v1", "disabled": False, "width": 2, "layers": [0, 1]}

    def test_complete_boundary_and_position_admission(self):
        records = [self.manifest()]
        for layer in (0, 1):
            for position in (0, 1):
                for op in ("attention", "ffn"):
                    before = [0, 0] if op == "attention" else [1, 1]
                    after = [1, 1] if op == "attention" else [2, 2]
                    records.append({"kind": "observation", "scenario": "s", "split": "train", "position": position,
                                    "sequence": 0, "token": position, "layer": layer, "operation": op,
                                    "before": before, "after": after, "delta": [1, 1]})
        records += [{"kind": "logits", "scenario": "s", "split": "train", "position": 1, "values": [1, 2]},
                    {"kind": "completion", "scenarios": 1}]
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "capture.jsonl"
            def read(rows):
                path.write_text("\n".join(json.dumps(r) for r in rows))
                return load(path)
            self.assertEqual(len(read(records)[1]), 4)
            with self.assertRaisesRegex(ValueError, "missing capture boundary"):
                read([r for r in records if r.get("layer") != 1])
            with self.assertRaisesRegex(ValueError, "missing capture position"):
                read([r for r in records if not (r.get("layer") == 1 and r.get("position") == 0)])
            broken = [dict(r, token=9) if r.get("operation") == "ffn" else r for r in records]
            with self.assertRaisesRegex(ValueError, "unaligned token"):
                read(broken)

    def test_future_state_target_is_distinct_from_residual(self):
        rng = np.random.default_rng(42)
        rows = []
        for i in range(60):
            x = rng.normal(size=4)
            delta = x * np.array([0.1, 0.2, 0.3, 0.4])
            rows.append({"before": x, "after": x + delta, "delta": delta, "scenario": f"s-{i}",
                         "position": 0, "split": "train" if i < 40 else "evaluation"})
        report, artifacts = analyze(rows, [2], [11], target_key="after")
        self.assertEqual(report["prediction_target"], "after")
        self.assertNotIn("residual_mean", artifacts[0])
        np.testing.assert_allclose(artifacts[0]["target_mean"], np.array([r["after"] for r in rows[:40]]).mean(axis=0))

    def test_exact_task_verifier_and_balanced_splits(self):
        cases = fixtures()
        self.assertEqual(len({(c["task"]["kind"], c["task"]["a"], c["task"]["b"]) for c in cases}), len(cases))
        for split in ("discovery", "train", "calibration", "validation", "evaluation"):
            choices = [verify(c) for c in cases if c["split"] == split]
            self.assertEqual(choices.count(0), choices.count(1))
        with self.assertRaisesRegex(ValueError, "rendered prompt"):
            verify(dict(cases[0], text="a different question"))

    def test_functional_report_requires_all_arms_and_steps(self):
        names = ["identity", "zero", "mean", "linear_regression", "pca_regression", "linear_jepa_inspired",
                 "matched_direct_residual", "future_state_latent", "sensitivity_plus_full", "sensitivity_minus_full",
                 "sensitivity_plus_half", "sensitivity_minus_half"]
        endpoints: dict[str, dict[str, Any]] = {"s1": {"split": "validation", "expected_choice": 0}, "s2": {"split": "evaluation", "expected_choice": 1}}
        records: list[dict[str, Any]] = [{"kind": "manifest"}]
        for scenario, endpoint in endpoints.items():
            records += [{"kind": "replay_check", "scenario": scenario, "logit_max_abs": 0}]
            for epsilon in (0.01, 0.005):
                records.append({"kind": "directional_sensitivity", "scenario": scenario, "epsilon": epsilon})
            for name in names:
                for step in range(4):
                    records.append({"kind": "comparison", "scenario": scenario, "split": endpoint["split"],
                        "arm": name, "step": step, "patch_applied": True, "reference_choice": endpoint["expected_choice"],
                        "candidate_choice": endpoint["expected_choice"] if name == "identity" else 1 - endpoint["expected_choice"],
                        "kl_reference_to_candidate": 0, "top1_agreement": True, "top10_overlap": 1, "logit_max_abs": 0})
        records.append({"kind": "completion", "scenarios": 2})
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "results.jsonl"
            def read(rows):
                path.write_text("\n".join(json.dumps(r) for r in rows))
                return summarize(path, endpoints)
            report = read(records)
            self.assertEqual(report["scores"]["evaluation"]["identity"]["candidate_accuracy"], 1)
            self.assertEqual(report["scores"]["evaluation"]["mean"]["candidate_accuracy"], 0)
            with self.assertRaisesRegex(ValueError, "arm/step coverage"):
                read([r for r in records if r.get("arm") != "future_state_latent"])
            declared = [{"kind": "manifest", "probe_manifest": {"arm_names": ["identity", "zero"], "sensitivity_pairs_per_scenario": 0}}]
            declared += [r for r in records[1:] if r["kind"] != "directional_sensitivity" and
                         (r["kind"] != "comparison" or r["arm"] in ("identity", "zero"))]
            self.assertEqual(len(read(declared)["scores"]["evaluation"]), 2)
            with self.assertRaisesRegex(ValueError, "arm/step coverage"):
                read([r for r in declared if r.get("arm") != "zero"])
            metric_records: list[dict[str, Any]] = [dict(declared[0], probe_manifest={"arm_names": ["identity", "zero"],
                "sensitivity_pairs_per_scenario": 2, "export_sensitivity_metric": True, "sensitivity_direction_names": ["x", "y"]})]
            metric_records += declared[1:-1]
            for scenario, endpoint in endpoints.items():
                for direction in ("x", "y"):
                    metric_records.append({"kind": "directional_sensitivity", "scenario": scenario, "split": endpoint["split"],
                        "epsilon": 0.01, "direction": direction, "center_error_relative": 0})
                for step in range(4):
                    metric_records.append({"kind": "sensitivity_metric", "scenario": scenario, "split": endpoint["split"],
                        "step": step, "directions": ["x", "y"], "input_gram": [[1, 0], [0, 1]],
                        "fisher_gram": [[2, 0], [0, 0]], "logit_gram": [[2, 0], [0, 1]]})
            metric_records.append(declared[-1])
            self.assertEqual(len(read(metric_records)["sensitivity_metrics"]), 8)
            with self.assertRaisesRegex(ValueError, "metric coverage"):
                read([r for r in metric_records if not (r["kind"] == "sensitivity_metric" and r["scenario"] == "s1" and r["step"] == 0)])
            with self.assertRaisesRegex(ValueError, "Gram matrix"):
                read([dict(r, fisher_gram=[[1, 0], [0, -1]]) if r["kind"] == "sensitivity_metric" else r for r in metric_records])

    def test_sidebands_are_bound_to_operation_layer_and_layout(self):
        manifest = {"layout": "test-layout", "architecture": "qwen3", "width": 4, "layers": [0, 1, 2],
                    "quantization": "test", "tokenizer": "test", "template_applied": False}
        artifact = {"schema": "alc-linear-sideband.v1", "manifest": {**manifest, "model_sha256": "model"},
                    "capture_sha256": "capture", "layer": 1, "operation": "ffn"}
        require_sideband_binding(artifact, manifest, "capture", "model", 1, "delta")
        for altered in (dict(artifact, layer=2), dict(artifact, operation="attention"),
                        dict(artifact, manifest={**artifact["manifest"], "width": 8})):
            with self.assertRaises(ValueError):
                require_sideband_binding(altered, manifest, "capture", "model", 1, "delta")

    def test_prediction_gradients_match_finite_differences(self):
        rng = np.random.default_rng(42)
        x, encoder, predictor = rng.normal(size=(7, 5)), rng.normal(size=(5, 3)), rng.normal(size=(3, 3))
        for readout in (None, rng.normal(size=(3, 4))):
            target = rng.normal(size=(7, 3 if readout is None else 4))
            _, gradients = prediction_loss_gradients(x, target, encoder, predictor, readout)
            for parameter, gradient in zip((encoder, predictor), gradients):
                for index in ((0, 0), (1, 2)):
                    original = parameter[index]
                    parameter[index] = original + 1e-6
                    plus = prediction_loss_gradients(x, target, encoder, predictor, readout)[0]
                    parameter[index] = original - 1e-6
                    minus = prediction_loss_gradients(x, target, encoder, predictor, readout)[0]
                    parameter[index] = original
                    self.assertAlmostEqual((plus - minus) / 2e-6, gradient[index], places=6)

    def test_conditioned_solver_closes_linear_fit_gap(self):
        rng = np.random.default_rng(42)
        x = rng.normal(size=(60, 6))
        coefficient = rng.normal(size=(6, 2))
        decoder = np.array([[1., 0., 0.], [0., 2., 0.]])
        teacher = np.array([[1., 0.], [0., 0.5], [0., 0.]])
        target = x @ coefficient
        y = target @ decoder
        rows = [{"scenario": f"s-{i}"} for i in range(60)]
        legacy = {"encoder": np.zeros((6, 2)), "predictor": np.eye(2),
                  "direct_encoder": np.zeros((6, 2)), "direct_predictor": np.eye(2)}
        _, report = fit_candidates(x[:40], y[:40], target[:40], teacher, decoder, legacy,
                                   rows[:40], x[40:], y[40:], rows[40:])
        self.assertIn(report["selected_method"], ("closed_form_ridge", "minimum_norm"))
        self.assertLess(report["methods"][report["selected_method"]]["calibration"]["token_mse"], 1e-6)
        self.assertLess(report["ridge_normal_equation_relative_residual"], 1e-10)
        self.assertLess(report["target_rescaling_output_max_abs_difference"], 1e-10)

    def test_new_final_tasks_are_disjoint_and_balanced(self):
        key = lambda c: (c["task"]["kind"], c["task"]["a"], c["task"]["b"])
        new = fresh_cases()
        self.assertFalse({key(c) for c in new} & {key(c) for c in fixtures()})
        self.assertEqual(len({key(c) for c in new}), len(new))
        for split, expected in (("validation", 4), ("evaluation", 8)):
            labels = [verify(c) for c in new if c["split"] == split]
            self.assertEqual(len(labels), expected)
            self.assertEqual(labels.count(0), labels.count(1))

    def test_linear_dynamics_is_independent_of_task_and_state_width(self):
        rng = np.random.default_rng(16)
        for width, rank, output_width in ((5, 2, 7), (9, 3, 4)):
            train, heldout = rng.normal(size=(80, width)), rng.normal(size=(10, width))
            transform, decoder = rng.normal(size=(width, rank)), rng.normal(size=(rank, output_width))
            for method in ("ridge", "minimum_norm"):
                encoder, predictor = fit_linear_dynamics(train, train @ transform, method, penalty=1e-8)
                candidate = {"input_mean": np.zeros(width), "input_scale": 2., "target_mean": np.ones(output_width),
                             "encoder": encoder, "predictor": predictor, "decoder": decoder}
                expected = heldout @ transform @ decoder + 1
                np.testing.assert_allclose(predict_dynamics(heldout * 2, candidate), expected, atol=1e-7)
                np.testing.assert_allclose(predict_dynamics(heldout[0] * 2, candidate), expected[0], atol=1e-7)
                with self.assertRaisesRegex(ValueError, "prediction arrays"):
                    predict_dynamics(np.zeros(width + 1), candidate)
                with self.assertRaisesRegex(ValueError, "prediction arrays"):
                    predict_dynamics(heldout, dict(candidate, input_scale=0))
        with self.assertRaisesRegex(ValueError, "training arrays"):
            fit_linear_dynamics(np.ones((4, 3)), np.ones((3, 2)))
        with self.assertRaisesRegex(ValueError, "solver configuration"):
            fit_linear_dynamics(train, train @ transform, "unknown")

    def test_residual_evaluation_is_disjoint_from_both_previous_fixtures(self):
        key = lambda c: (c["task"]["kind"], c["task"]["a"], c["task"]["b"])
        cases = fresh_cases(143)
        self.assertFalse({key(c) for c in cases} & {key(c) for c in fixtures() + fresh_cases()})
        for split in ("validation", "evaluation"):
            labels = [verify(c) for c in cases if c["split"] == split]
            self.assertEqual(labels.count(0), labels.count(1))

    def test_functional_metric_tracks_distribution_and_null_directions(self):
        basis = np.eye(4)[:, :2]
        jacobian = np.array([[8., 1.], [-8., 1.], [0., 1.]])
        p = np.ones(3) / 3
        gram = jacobian.T @ (np.diag(p) - np.outer(p, p)) @ jacobian
        for error in (np.array([1e-3, 0, 0, 0]), np.array([0, 1e-2, 0, 0])):
            predicted, outside = project_error(basis, gram, error)
            logits = jacobian @ error[:2]
            logp = logits - np.log(np.exp(logits).sum())
            actual = float(np.sum(p * (np.log(p) - logp)))
            self.assertLess(abs(predicted - actual), 1e-8)
            self.assertEqual(outside, 0)
        predicted, outside = project_error(basis, gram, np.array([0, 0, 2., 0]))
        self.assertEqual(predicted, 0)
        self.assertEqual(outside, 4)
        with self.assertRaisesRegex(ValueError, "indefinite"):
            project_error(basis, np.diag([1, -1]), np.ones(4))
        with self.assertRaisesRegex(ValueError, "inputs"):
            project_error(basis * 2, gram, np.ones(4))

    def test_nonnegative_metric_calibration_uses_only_supplied_rows(self):
        x = np.arange(1., 6.)
        offset = x * 0.5
        scale = fit_nonnegative_scale(x, x * 2 + offset, offset)
        self.assertEqual(scale, 2)
        self.assertEqual(fit_nonnegative_scale(x, np.zeros(5), offset), 0)
        self.assertEqual(prediction_error(x * scale, x * 2, 1e-6), 0)
        with self.assertRaisesRegex(ValueError, "inputs"):
            fit_nonnegative_scale(x, [-1] * 5)

    def test_sensitivity_fixture_separates_contexts_and_scoring(self):
        fixture = sensitivity_cases()
        self.assertEqual(len(fixture), 8)
        identities = [json.dumps(c["task"], sort_keys=True) for c in fixture]
        self.assertEqual(len(set(identities)), 8)
        for split in ("validation", "evaluation"):
            selected = [c for c in fixture if c["split"] == split]
            self.assertEqual(len({c["task"]["kind"] for c in selected}), 4)
            self.assertEqual(sum(verify_case(c) for c in selected), 2)
        with self.assertRaisesRegex(ValueError, "fixture"):
            verify_case(dict(fixture[0], text="a different problem"))

    def test_sensitivity_selection_does_not_use_final_measurements(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            for radius in range(2):
                wave = root / f"radius-{radius}"; wave.mkdir()
                errors, comparisons, metrics = {}, [], []
                for i in range(8):
                    scenario, split = f"s{i}", "validation" if i < 4 else "evaluation"
                    gram = np.diag([2., 5., 11.]) * (1 + i * 0.1)
                    data = {"mixture": ([1., 0, 0], 0.), "outside": ([0., 0, 0], 1.),
                            "ridge": ([0., 0.2, 0], 2.), "latent": ([0., 0, 0.3], 3.)}
                    errors[scenario] = {"split": split, "family": "synthetic", "errors": {}}
                    for arm, (c, outside) in data.items():
                        coefficients = np.array(c)
                        errors[scenario]["errors"][arm] = {"coefficients": c,
                            "squared_norm": float(coefficients @ coefficients + outside), "outside_squared_norm": outside}
                        for step in range(4):
                            comparisons.append({"scenario": scenario, "split": split, "arm": arm, "step": step,
                                "kl_reference_to_candidate": float(coefficients @ gram @ coefficients / 2 + outside * 0.7)})
                    for step in range(4):
                        metrics.append({"scenario": scenario, "split": split, "step": step,
                            "fisher_gram": (gram * (1.05 if radius == 0 else 1)).tolist(), "input_gram": np.eye(3).tolist()})
                (wave / "errors.json").write_text(json.dumps(errors))
                (wave / "report.json").write_text(json.dumps({"comparisons": comparisons, "sensitivity_metrics": metrics,
                    "scores": {}, "completion": {"scenarios": 8}}))
            summarize_sensitivity(root)
            original = json.loads((root / "study.json").read_text())
            self.assertEqual(original["selected"]["method"], "fisher_with_floor")
            for radius in range(2):
                path = root / f"radius-{radius}" / "report.json"
                report = json.loads(path.read_text())
                for row in report["comparisons"]:
                    if row["split"] == "evaluation":
                        row["kl_reference_to_candidate"] *= 100
                path.write_text(json.dumps(report))
            summarize_sensitivity(root)
            changed = json.loads((root / "study.json").read_text())
            self.assertEqual(original["selected"], changed["selected"])
            for a, b in zip(original["candidates"], changed["candidates"]):
                self.assertEqual(a["steps"]["0"]["outside_scale"], b["steps"]["0"]["outside_scale"])

    def test_scale_normalization_and_non_transitive_stability(self):
        rng = np.random.default_rng(42)
        for width in (7, 29):
            state, direction = rng.normal(size=width), rng.normal(size=width)
            delta = rms_perturbation(state, direction, 0.02)
            self.assertAlmostEqual(np.linalg.norm(delta) / np.linalg.norm(state), 0.02)
            np.testing.assert_allclose(delta, rms_perturbation(state, direction * 13, 0.02))
        # Adjacent tolerable changes do not authorize a drifting full interval.
        e = np.array([[1.], [1.4], [1.9]])
        intervals = stable_intervals(e, np.ones((2, 1)), 1e-10)
        self.assertIn((0, 1), intervals)
        self.assertIn((1, 2), intervals)
        self.assertNotIn((0, 2), intervals)
        self.assertFalse(stable_intervals(e, np.zeros((2, 1)), 1e-10))
        self.assertAlmostEqual(rank_correlation([1, 2, 3], [3, 2, 1]), -1)
        self.assertIsNone(rank_correlation([1, 1], [2, 3]))
        self.assertEqual(fit_nonnegative_l1([1, 1, 1], [2, 2, 100]), 2)

    def test_scale_final_tasks_are_new_and_do_not_select_settings(self):
        development, final = scale_fixtures()
        self.assertFalse({json.dumps(c["task"], sort_keys=True) for c in development} &
                         {json.dumps(c["task"], sort_keys=True) for c in final})
        self.assertEqual(sum(verify_case(c) for c in final), 4)
        contexts = {}
        for i in range(12):
            split = "discovery" if i < 4 else "calibration" if i < 8 else "evaluation"
            x = {"split": split, "scales": {}, "adjacent": {}, "errors": {}, "actual": {}}
            for s in range(5):
                x["scales"][str(s)] = {"fisher": [[2., 0], [0, 4.]], "finite_energy": [2., 4.], "logit": [[2., 0], [0, 4.]]}
                if s < 4:x["adjacent"][str(s)] = {"fisher_cosine": [1., 1.]}
            for arm, coefficients, outside in (("ridge", [1., 0], 0.), ("compact", [1., 0.5], 2.)):
                c = np.array(coefficients)
                x["errors"][arm] = {"coefficients": coefficients, "norm_squared": float(c @ c + outside), "outside_squared": outside}
                x["actual"][arm] = float(c @ np.diag([2., 4.]) @ c / 2 + outside)
            contexts[str(i)] = x
        first = select_scales({"contexts": contexts})
        for c in contexts.values():
            if c["split"] == "evaluation":
                c["actual"] = {"ridge": 1e8, "compact": 1e12}
        self.assertEqual(first, select_scales({"contexts": contexts}))

    def test_scale_grid_is_explicit_and_not_fixed_to_five_points(self):
        for invalid in ([0, 1], [1, 1], [2, 1], [float("nan"), 1], [1]):
            with self.assertRaises(ValueError):
                validate_scales(invalid)
        self.assertEqual(validate_scales([0.01, 0.1, 0.5]), [0.01, 0.1, 0.5])
        contexts = {}
        for i in range(8):
            contexts[str(i)] = {"split": "discovery" if i < 4 else "calibration",
                "scales": {str(j): {"fisher": [[2., 0], [0, 2.]], "finite_energy": [2., 2.],
                    "logit": [[2., 0], [0, 2.]]} for j in range(3)},
                "adjacent": {str(j): {"fisher_cosine": [1., 1.]} for j in range(2)},
                "errors": {a: {"coefficients": [1., 0], "outside_squared": 0., "norm_squared": 1.} for a in ("ridge", "compact")},
                "actual": {"ridge": 1., "compact": 1.}}
        self.assertEqual(energy_arrays(contexts["0"])[0].shape, (3, 2))
        selected = select_scales({"contexts": contexts})["selected"]
        self.assertEqual((selected["start"], selected["end"]), (0, 2))

    def test_scale_native_coverage_includes_checkpoint_and_one_sided_data(self):
        protocol = {"arm_names": ["identity"], "horizon": 0, "prefix_replay": "state_seq",
            "sensitivity_pairs_per_scenario": 1, "sensitivity_direction_names": ["d"],
            "export_sensitivity_metric": True, "export_difference_diagnostics": True}
        records: list[dict[str, Any]] = [{"kind": "manifest", "probe_manifest": protocol}]
        endpoints = {"a": {"split": "validation", "expected_choice": 0}, "b": {"split": "evaluation", "expected_choice": 1}}
        for scenario, endpoint in endpoints.items():
            records += [{"kind": "replay_check", "scenario": scenario, "logit_max_abs": 0},
                {"kind": "checkpoint_check", "scenario": scenario, "logit_max_abs": 0, "bytes": 128},
                {"kind": "directional_sensitivity", "scenario": scenario, "split": endpoint["split"], "direction": "d", "epsilon": 0.1, "center_error_relative": 0},
                {"kind": "sensitivity_metric", "scenario": scenario, "split": endpoint["split"], "step": 0, "directions": ["d"],
                 "fisher_gram": [[1]], "input_gram": [[1]], "logit_gram": [[1]]},
                {"kind": "difference_diagnostics", "scenario": scenario, "step": 0, "direction": "d", "order": ["central", "forward", "backward"],
                 "fisher_gram": np.eye(3).tolist(), "logit_gram": np.eye(3).tolist()},
                {"kind": "comparison", "scenario": scenario, "split": endpoint["split"], "arm": "identity", "step": 0,
                 "patch_applied": True, "reference_choice": 0, "candidate_choice": 0, "kl_reference_to_candidate": 0,
                 "top1_agreement": True, "top10_overlap": 1, "logit_max_abs": 0}]
        records.append({"kind": "completion", "scenarios": 2})
        with tempfile.TemporaryDirectory() as d:
            path = Path(d) / "results.jsonl"
            def read(rows):
                path.write_text("\n".join(json.dumps(r) for r in rows))
                return summarize(path, endpoints)
            self.assertEqual(len(read(records)["difference_diagnostics"]), 2)
            with self.assertRaisesRegex(ValueError, "checkpoint"):
                read([r for r in records if r["kind"] != "checkpoint_check"])
            with self.assertRaisesRegex(ValueError, "difference diagnostics"):
                read([r for r in records if r["kind"] != "difference_diagnostics"])

    def test_native_response_profiles_require_complete_verified_observations(self):
        protocol = {"arm_names": ["identity", "candidate"], "horizon": 0, "prefix_replay": "state_seq",
            "scoring_partitions": ["evaluation"],
            "sensitivity_pairs_per_scenario": 0, "measure_response_profile": True, "profile_rank": 1,
            "profile_key": "numeric-profile", "profile_scales": [0.01, 0.1], "profile_max_evaluations": 6}
        endpoints = {"a": {"split": "evaluation", "expected_choice": 0}}
        records: list[dict[str, Any]] = [{"kind": "manifest", "probe_manifest": protocol},
            {"kind": "replay_check", "scenario": "a", "logit_max_abs": 0},
            {"kind": "checkpoint_check", "scenario": "a", "logit_max_abs": 0, "bytes": 128}]
        for arm, kl in (("identity", 0), ("candidate", 0.01)):
            records.append({"kind": "comparison", "scenario": "a", "split": "evaluation", "arm": arm, "step": 0,
                "patch_applied": True, "reference_choice": 0, "candidate_choice": 0, "kl_reference_to_candidate": kl,
                "top1_agreement": True, "top10_overlap": 1, "logit_max_abs": 0})
        record = {"kind": "response_profile", "scenario": "a", "split": "evaluation", "evaluations": 6,
            "identity_logit_max_abs": 0, "profile": {"key": "numeric-profile", "state_norm": 2,
                "curves": [{"amplitudes": [0.02, 0.2], "positive_kl": [0.001, 0.01], "negative_kl": [0.001, 0.02]}]},
            "errors": [{"name": "candidate", "coefficients": [0.2], "outside_squared": 0, "actual_kl": 0.01}]}
        records += [record, {"kind": "completion", "scenarios": 1}]
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "results.jsonl"
            def read(rows):
                path.write_text("\n".join(json.dumps(r) for r in rows))
                return summarize(path, endpoints)
            self.assertEqual(len(read(records)["response_profiles"]), 1)
            with self.assertRaisesRegex(ValueError, "profile coverage"):
                read([r for r in records if r["kind"] != "response_profile"])
            record["errors"][0]["actual_kl"] = 0.02
            with self.assertRaisesRegex(ValueError, "error observation"):
                read(records)
            record["errors"][0]["actual_kl"] = 0.01
            record["evaluations"] = 5
            with self.assertRaisesRegex(ValueError, "identity mismatch"):
                read(records)

            record["evaluations"] = 6
            protocol["horizon"] = protocol["profile_horizon"] = 1
            extra = []
            for row in records:
                if row["kind"] == "comparison":
                    next_row = dict(row, step=1)
                    next_row["kl_reference_to_candidate"] *= 2
                    extra.append(next_row)
            continuation = json.loads(json.dumps(record))
            continuation.update(kind="trajectory_response_profile", step=1)
            continuation["errors"][0]["actual_kl"] = 0.02
            with self.assertRaisesRegex(ValueError, "trajectory response profile coverage"):
                read(records[:-1] + extra + records[-1:])
            self.assertEqual(len(read(records[:-1] + extra + [continuation] + records[-1:])["trajectory_response_profiles"]), 1)
            continuation["errors"][0]["actual_kl"] = 0.01
            with self.assertRaisesRegex(ValueError, "error observation"):
                read(records[:-1] + extra + [continuation] + records[-1:])

    def test_trajectory_metric_averages_separate_step_responses(self):
        from measurement_transfer import metric_report
        frames: list[dict[str, Any]] = []
        for step in (1, 2, 3):
            frames.append({"scenario": "numeric", "step": step, "kind": "trajectory_response_profile",
                "profile": {"key": "basis", "state_norm": 1., "curves": [{"amplitudes": [.1, .2],
                    "positive_kl": [.01 * step, .04 * step], "negative_kl": [.02 * step, .05 * step]}]},
                "errors": [{"name": "numeric", "coefficients": [.1], "outside_squared": .2, "actual_kl": .03 * step}]})
        report = {"response_profiles": [], "trajectory_response_profiles": frames}
        aggregate = metric_report(report, "continuation")["response_profiles"][0]
        self.assertAlmostEqual(aggregate["errors"][0]["actual_kl"], .06)
        np.testing.assert_allclose(aggregate["profile"]["curves"][0]["positive_kl"], [.02, .08])
        self.assertEqual(report["trajectory_response_profiles"][0]["profile"]["key"], "basis")
        frames[1]["profile"]["curves"][0]["amplitudes"][0] = .11
        with self.assertRaisesRegex(ValueError, "displacement mismatch"):
            metric_report(report, "continuation")

    def test_transfer_final_prompts_do_not_reuse_consumed_prompts(self):
        consumed = {row["text"].split("\nA:")[0] for rows in calibration_fixtures().values() for row in rows}
        final = calibration_fixtures((("transfer_evaluation", 16, 600),))["transfer_evaluation"]
        self.assertTrue(all(row["text"].split("\nA:")[0] not in consumed for row in final))
        self.assertEqual(sum(verify_calibration(row) for row in final), 8)


if __name__ == "__main__":
    unittest.main()
