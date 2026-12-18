# Instances by function

The routed hierarchy's instances each function sums.

| Function | Instances |
|---|---|
| detection | `sync_metric_U0`, `sync_detect_U0` |
| CFO estimation | `(sync_estimate_U0)`, `grp_cordic_angle_*`, `grp_sync_estimate_Pipeline_est_receive_*`, `grp_sync_estimate_Pipeline_est_fine_*` |
| timing search | `grp_sync_estimate_Pipeline_est_corr_fu_*`, `grp_sync_estimate_Pipeline_est_corr_fill_*`, `win_*` |
| correction and output | `grp_sync_estimate_Pipeline_est_derotate_*`, `sync_output_U0` |
| prefilter | `sync_prefilter_U0` |
| channels between stages | `*_U` |
