#ifndef TELEMETRY_H
#define TELEMETRY_H

#define SERIES_CAP 100
#define INCIDENT_CAP 100
#define NODE_COUNT 3
#define ZERO_EPS 1e-6f

#define CALC_VALID 0
#define CALC_NO_PREV 1
#define CALC_ZERO_DIV 2
#define CALC_BAD_ARG 3
#define CALC_NAN_VAL 4

#define NODE_OK 0
#define NODE_ANOMALY 1
#define NODE_FAULT 2
#define NODE_MISSING 3

#define FILE_OK 0
#define FILE_ERR_OPEN 1
#define FILE_ERR_EMPTY 2
#define FILE_ERR_FORMAT 3
#define FILE_ERR_NODE 4
#define FILE_ERR_OVERFLOW 5

typedef struct {
    int tick;
    float value;
    float q;
    int code;
    int status;
} Sample;

typedef struct {
    const char* tag;
    Sample items[SERIES_CAP];
    int len;
} NodeSeries;

typedef struct {
    int time;
    int type;
    int first;
    int second;
} Incident;

int fill_variant_preset(NodeSeries nodes[NODE_COUNT]);
int read_file_series(const char* filename, NodeSeries nodes[NODE_COUNT], int* out_max_tick);
int read_manual_series(NodeSeries nodes[NODE_COUNT], int* out_max_tick);
int evaluate_log_ratio(float curr_val, float prev_val, float* out_q);
int classify_sample(const Sample items[], int pos, int len);
int process_node_series(NodeSeries* series, int step_k);
int node_status_at_tick(const NodeSeries* series, int tick);
int majority_rule(int dsk_st, int net_st, int api_st);
int detect_incidents(const NodeSeries nodes[NODE_COUNT], int max_tick, Incident log_buf[]);
void print_raw_series(const NodeSeries nodes[NODE_COUNT]);
void analyze_and_report(NodeSeries nodes[NODE_COUNT], int max_tick, int step_k, Incident log_buf[]);

#endif
