# Oracle opportunity diagnosis

Purpose: mechanical_smoke. 2 formulations, 1 pairs, 1 scenarios; four candidates.

Candidate indices: 0 = 7 -> 2/write; 1 = 7 -> 2/read; 2 = 11 -> 4/write; 3 = 11 -> 4/read. The raw oracle uses answer labels and maximization with abstention. A positive ceiling alone is not evidence of useful information transfer. A-to-B choice uses A labels only; negative B effects are retained.

| Group | Metric | Mean | Median | Scenario bootstrap 95% | Positive / negative / near-zero |
| --- | --- | ---: | ---: | --- | --- |
| all | oracle_R | +0.110375 | +0.110375 | [0.11037539453593226, 0.11037539453593226] | 1 / 0 / 0 |
| all | oracle_control | +0.009116 | +0.009116 | [0.009116342611232398, 0.009116342611232398] | 1 / 0 / 0 |
| all | oracle_gap | +0.101259 | +0.101259 | [0.10125905192469986, 0.10125905192469986] | 1 / 0 / 0 |
| all | transfer_R | +0.035373 | +0.035373 | [0.03537290500417356, 0.03537290500417356] | 1 / 0 / 0 |
| all | transfer_control | +0.000000 | +0.000000 | [0.0, 0.0] | 0 / 0 / 1 |
| all | transfer_gap | +0.035373 | +0.035373 | [0.03537290500417356, 0.03537290500417356] | 1 / 0 / 0 |
| all | fixed_R_0 | +0.061783 | +0.061783 | [0.061782873541083916, 0.061782873541083916] | 1 / 0 / 0 |
| all | fixed_R_1 | -0.030683 | -0.030683 | [-0.030682711958565534, -0.030682711958565534] | 0 / 1 / 0 |
| all | fixed_R_2 | -0.038484 | -0.038484 | [-0.03848378601697533, -0.03848378601697533] | 0 / 1 / 0 |
| all | fixed_R_3 | -0.238687 | -0.238687 | [-0.23868708761869684, -0.23868708761869684] | 0 / 1 / 0 |
| all | fixed_control_0 | -0.086386 | -0.086386 | [-0.08638570874893858, -0.08638570874893858] | 0 / 1 / 0 |
| all | fixed_control_1 | -0.071097 | -0.071097 | [-0.0710974505870503, -0.0710974505870503] | 0 / 1 / 0 |
| all | fixed_control_2 | -0.065879 | -0.065879 | [-0.0658788318757253, -0.0658788318757253] | 0 / 1 / 0 |
| all | fixed_control_3 | -0.164039 | -0.164039 | [-0.16403915952056636, -0.16403915952056636] | 0 / 1 / 0 |
| retrieval | oracle_R | +0.110375 | +0.110375 | [0.11037539453593226, 0.11037539453593226] | 1 / 0 / 0 |
| retrieval | oracle_control | +0.009116 | +0.009116 | [0.009116342611232398, 0.009116342611232398] | 1 / 0 / 0 |
| retrieval | oracle_gap | +0.101259 | +0.101259 | [0.10125905192469986, 0.10125905192469986] | 1 / 0 / 0 |
| retrieval | transfer_R | +0.035373 | +0.035373 | [0.03537290500417356, 0.03537290500417356] | 1 / 0 / 0 |
| retrieval | transfer_control | +0.000000 | +0.000000 | [0.0, 0.0] | 0 / 0 / 1 |
| retrieval | transfer_gap | +0.035373 | +0.035373 | [0.03537290500417356, 0.03537290500417356] | 1 / 0 / 0 |
| retrieval | fixed_R_0 | +0.061783 | +0.061783 | [0.061782873541083916, 0.061782873541083916] | 1 / 0 / 0 |
| retrieval | fixed_R_1 | -0.030683 | -0.030683 | [-0.030682711958565534, -0.030682711958565534] | 0 / 1 / 0 |
| retrieval | fixed_R_2 | -0.038484 | -0.038484 | [-0.03848378601697533, -0.03848378601697533] | 0 / 1 / 0 |
| retrieval | fixed_R_3 | -0.238687 | -0.238687 | [-0.23868708761869684, -0.23868708761869684] | 0 / 1 / 0 |
| retrieval | fixed_control_0 | -0.086386 | -0.086386 | [-0.08638570874893858, -0.08638570874893858] | 0 / 1 / 0 |
| retrieval | fixed_control_1 | -0.071097 | -0.071097 | [-0.0710974505870503, -0.0710974505870503] | 0 / 1 / 0 |
| retrieval | fixed_control_2 | -0.065879 | -0.065879 | [-0.0658788318757253, -0.0658788318757253] | 0 / 1 / 0 |
| retrieval | fixed_control_3 | -0.164039 | -0.164039 | [-0.16403915952056636, -0.16403915952056636] | 0 / 1 / 0 |

Both oracles search the same four matched intervention budgets. Fixed candidates are listed individually, not selected as a generalizing winner.
All intervals resample whole scenarios, preserving operations and both formulations. They are exploratory pointwise intervals without multiplicity correction.
All pairs, including A-abstentions and negative transfer outcomes, are retained. Conditional selection counts are in JSON. Internal Pass B attention is not pooled with A.
The result only bounds opportunity for these four interventions, these synthetic state-tracking tasks and this forced-choice margin metric. It is not a global ceiling on Recirculation or free-generation quality.
