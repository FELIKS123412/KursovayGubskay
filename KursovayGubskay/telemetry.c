#ifdef _MSC_VER
#define _CRT_SECURE_NO_WARNINGS
#endif

#include <stdio.h>
#include <math.h>
#include <string.h>
#include <ctype.h>
#include "telemetry.h"

int fill_variant_preset(NodeSeries nodes[NODE_COUNT]) {
    const int dsk_t[7] = { 1, 2, 2, 3, 4, 4, 5 };
    const float dsk_v[7] = { 45.5f, 48.3f, 46.0f, 46.5f, 47.0f, 49.3f, 52.9f };
    const float net_v[5] = { 55.6f, 53.6f, 57.0f, 55.0f, 53.0f };
    const float api_v[5] = { 33.9f, 33.1f, 32.4f, 31.6f, 30.9f };
    int i;

    nodes[0].len = 7;
    for (i = 0; i < 7; i++) {
        nodes[0].items[i].tick = dsk_t[i];
        nodes[0].items[i].value = dsk_v[i];
    }
    nodes[1].len = 5;
    nodes[2].len = 5;
    for (i = 0; i < 5; i++) {
        nodes[1].items[i].tick = i + 1;
        nodes[1].items[i].value = net_v[i];
        nodes[2].items[i].tick = i + 1;
        nodes[2].items[i].value = api_v[i];
    }
    return 5;
}

int read_file_series(const char* filename, NodeSeries nodes[NODE_COUNT], int* out_max_tick) {
    FILE* fp;
    NodeSeries draft[NODE_COUNT] = { {"DSK"}, {"NET"}, {"API"} };
    Sample tmp;
    char tag[16];
    int ch, i, j, tick, node_idx;
    int total = 0;
    int need_next = 0;
    int max_t = 0;
    float val;

    fp = fopen(filename, "r");
    if (fp == NULL) {
        return FILE_ERR_OPEN;
    }

    for (;;) {
        while ((ch = fgetc(fp)) != EOF && isspace((unsigned char)ch)) {}
        if (ch == EOF) {
            break;
        }
        ungetc(ch, fp);

        i = 0;
        while ((ch = fgetc(fp)) != EOF && ch != ',' && !isspace((unsigned char)ch)) {
            if (i < 15) {
                tag[i++] = (char)ch;
            }
        }
        tag[i] = '\0';
        if (i == 0) {
            fclose(fp);
            return FILE_ERR_FORMAT;
        }
        while (ch != EOF && isspace((unsigned char)ch)) {
            ch = fgetc(fp);
        }
        if (ch != ',') {
            fclose(fp);
            return FILE_ERR_FORMAT;
        }

        if (strcmp(tag, "DSK") == 0) {
            node_idx = 0;
        } else if (strcmp(tag, "NET") == 0) {
            node_idx = 1;
        } else if (strcmp(tag, "API") == 0) {
            node_idx = 2;
        } else {
            fclose(fp);
            return FILE_ERR_NODE;
        }

        if (fscanf(fp, "%d", &tick) != 1 || tick <= 0) {
            fclose(fp);
            return FILE_ERR_FORMAT;
        }
        while ((ch = fgetc(fp)) == ' ' || ch == '\t') {}
        if (ch != ',') {
            fclose(fp);
            return FILE_ERR_FORMAT;
        }

        if (fscanf(fp, "%f", &val) != 1 || !isfinite(val)) {
            fclose(fp);
            return FILE_ERR_FORMAT;
        }
        while ((ch = fgetc(fp)) == ' ' || ch == '\t') {}
        if (ch == ',') {
            need_next = 1;
        } else if (ch == '\n' || ch == '\r' || ch == EOF) {
            need_next = 0;
        } else {
            fclose(fp);
            return FILE_ERR_FORMAT;
        }

        if (draft[node_idx].len >= SERIES_CAP) {
            fclose(fp);
            return FILE_ERR_OVERFLOW;
        }

        draft[node_idx].items[draft[node_idx].len].tick = tick;
        draft[node_idx].items[draft[node_idx].len].value = val;
        draft[node_idx].len++;
        if (tick > max_t) {
            max_t = tick;
        }
        total++;
    }

    fclose(fp);

    if (total == 0) {
        return FILE_ERR_EMPTY;
    }
    if (need_next) {
        return FILE_ERR_FORMAT;
    }

    for (node_idx = 0; node_idx < NODE_COUNT; node_idx++) {
        for (i = 1; i < draft[node_idx].len; i++) {
            tmp = draft[node_idx].items[i];
            j = i - 1;
            while (j >= 0 && draft[node_idx].items[j].tick > tmp.tick) {
                draft[node_idx].items[j + 1] = draft[node_idx].items[j];
                j--;
            }
            draft[node_idx].items[j + 1] = tmp;
        }
        nodes[node_idx] = draft[node_idx];
    }

    *out_max_tick = max_t;
    return FILE_OK;
}

int read_manual_series(NodeSeries nodes[NODE_COUNT], int* out_max_tick) {
    NodeSeries draft[NODE_COUNT] = { {"DSK"}, {"NET"}, {"API"} };
    int count, i, rc, ch;
    float v0, v1, v2;

    rc = scanf("%d", &count);
    if (rc == EOF) {
        return -1;
    }
    if (rc != 1 || count < 1 || count > SERIES_CAP) {
        while ((ch = getchar()) != '\n' && ch != EOF) {}
        return 0;
    }

    for (i = 0; i < count; i++) {
        rc = scanf("%f %f %f", &v0, &v1, &v2);
        if (rc == EOF) {
            return -1;
        }
        if (rc != 3 || !isfinite(v0) || !isfinite(v1) || !isfinite(v2)) {
            while ((ch = getchar()) != '\n' && ch != EOF) {}
            return 0;
        }
        draft[0].items[i].tick = i + 1;
        draft[0].items[i].value = v0;
        draft[1].items[i].tick = i + 1;
        draft[1].items[i].value = v1;
        draft[2].items[i].tick = i + 1;
        draft[2].items[i].value = v2;
    }

    for (i = 0; i < NODE_COUNT; i++) {
        draft[i].len = count;
        nodes[i] = draft[i];
    }
    *out_max_tick = count;
    return 1;
}

int evaluate_log_ratio(float curr_val, float prev_val, float* out_q) {
    float ratio, res;

    if (!isfinite(curr_val) || !isfinite(prev_val)) {
        return CALC_NAN_VAL;
    }
    if (fabsf(prev_val) < ZERO_EPS) {
        return CALC_ZERO_DIV;
    }
    ratio = curr_val / prev_val;
    if (!isfinite(ratio)) {
        return CALC_NAN_VAL;
    }
    if (ratio <= 0.0f) {
        return CALC_BAD_ARG;
    }
    res = logf(ratio);
    if (!isfinite(res)) {
        return CALC_NAN_VAL;
    }
    *out_q = res;
    return CALC_VALID;
}

int classify_sample(const Sample items[], int pos, int len) {
    if (pos < 0 || pos >= len) {
        return NODE_FAULT;
    }
    if (items[pos].code == CALC_NO_PREV) {
        return NODE_OK;
    }
    if (items[pos].code != CALC_VALID) {
        return NODE_FAULT;
    }
    if (pos == 0 || pos == len - 1 ||
        items[pos - 1].code != CALC_VALID || items[pos + 1].code != CALC_VALID) {
        return NODE_OK;
    }
    return (items[pos].q > items[pos - 1].q && items[pos].q > items[pos + 1].q)
        ? NODE_ANOMALY : NODE_OK;
}

int process_node_series(NodeSeries* series, int step_k) {
    int i, faults = 0;

    for (i = 0; i < series->len; i++) {
        if (i < step_k) {
            series->items[i].code = CALC_NO_PREV;
            series->items[i].q = 0.0f;
        } else {
            series->items[i].code = evaluate_log_ratio(
                series->items[i].value, series->items[i - step_k].value,
                &series->items[i].q);
            if (series->items[i].code != CALC_VALID) {
                faults++;
            }
        }
    }
    for (i = 0; i < series->len; i++) {
        series->items[i].status = classify_sample(series->items, i, series->len);
    }
    return faults;
}

int node_status_at_tick(const NodeSeries* series, int tick) {
    int i, seen = 0, had_fault = 0;

    for (i = 0; i < series->len; i++) {
        if (series->items[i].tick == tick) {
            seen = 1;
            if (series->items[i].status == NODE_ANOMALY) {
                return NODE_ANOMALY;
            }
            if (series->items[i].status == NODE_FAULT) {
                had_fault = 1;
            }
        }
    }
    if (!seen) {
        return NODE_MISSING;
    }
    return had_fault ? NODE_FAULT : NODE_OK;
}

int majority_rule(int dsk_st, int net_st, int api_st) {
    int a = (dsk_st == NODE_ANOMALY);
    int b = (net_st == NODE_ANOMALY);
    int c = (api_st == NODE_ANOMALY);
    int present = (dsk_st != NODE_MISSING) + (net_st != NODE_MISSING) + (api_st != NODE_MISSING);

    if (present == 3) {
        return (a && b) || (a && c) || (b && c);
    }
    return (present == 2) && ((a + b + c) == 2);
}

int detect_incidents(const NodeSeries nodes[NODE_COUNT], int max_tick, Incident log_buf[]) {
    int tick, id, f, s, total = 0;
    int st[NODE_COUNT];

    for (tick = 1; tick <= max_tick && total < INCIDENT_CAP; tick++) {
        for (id = 0; id < NODE_COUNT; id++) {
            st[id] = node_status_at_tick(&nodes[id], tick);
        }
        if (majority_rule(st[0], st[1], st[2])) {
            f = -1;
            s = -1;
            for (id = 0; id < NODE_COUNT; id++) {
                if (st[id] == NODE_ANOMALY) {
                    if (f == -1) {
                        f = id;
                    } else if (s == -1) {
                        s = id;
                    }
                }
            }
            log_buf[total].time = tick;
            log_buf[total].type = 1;
            log_buf[total].first = f;
            log_buf[total].second = s;
            total++;
        }
    }
    return total;
}

void print_raw_series(const NodeSeries nodes[NODE_COUNT]) {
    int i, j;

    for (i = 0; i < NODE_COUNT; i++) {
        printf("  %s (%d): ", nodes[i].tag, nodes[i].len);
        for (j = 0; j < nodes[i].len; j++) {
            printf("[t=%d: %.2f] ", nodes[i].items[j].tick, nodes[i].items[j].value);
        }
        puts("");
    }
    puts("");
}

void analyze_and_report(NodeSeries nodes[NODE_COUNT], int max_tick, int step_k, Incident log_buf[]) {
    const char* st_names[4] = { "НОРМА", "АНОМАЛИЯ", "ОШИБКА", "нет данных" };
    const char* tags[NODE_COUNT] = { "DSK", "NET", "API" };
    int idx, i, t, s0, s1, s2;
    int err_total = 0;
    int inc_total;

    for (idx = 0; idx < NODE_COUNT; idx++) {
        err_total += process_node_series(&nodes[idx], step_k);
    }
    inc_total = detect_incidents(nodes, max_tick, log_buf);

    printf("\n=== ОТЧЁТ (отсчетов: %d, шаг k = %d) ===\n", max_tick, step_k);
    for (idx = 0; idx < NODE_COUNT; idx++) {
        printf("\nУзел %s (%d изм.):\n", nodes[idx].tag, nodes[idx].len);
        puts("No   Время  X[i]     X[i-k]   Q[i]             Статус");
        for (i = 0; i < nodes[idx].len; i++) {
            printf("%-4d %-6d %-8.2f ", i + 1, nodes[idx].items[i].tick, nodes[idx].items[i].value);
            if (i < step_k) {
                printf("%-8s %-16s ", "---", "--- (i < k)");
            } else {
                printf("%-8.2f ", nodes[idx].items[i - step_k].value);
                if (nodes[idx].items[i].code == CALC_ZERO_DIV) {
                    printf("%-16s ", "ОШИБКА (/0)");
                } else if (nodes[idx].items[i].code == CALC_BAD_ARG) {
                    printf("%-16s ", "ОШИБКА (ln<=0)");
                } else if (nodes[idx].items[i].code == CALC_NAN_VAL) {
                    printf("%-16s ", "ОШИБКА (NaN)");
                } else {
                    printf("%-+16.5f ", nodes[idx].items[i].q);
                }
            }
            puts(st_names[nodes[idx].items[i].status]);
        }
    }

    puts("\nСводка по отсчетам:\nВремя  DSK         NET         API         Инцидент");
    for (t = 1; t <= max_tick; t++) {
        s0 = node_status_at_tick(&nodes[0], t);
        s1 = node_status_at_tick(&nodes[1], t);
        s2 = node_status_at_tick(&nodes[2], t);
        printf("%-6d %-11s %-11s %-11s %s\n",
            t, st_names[s0], st_names[s1], st_names[s2],
            majority_rule(s0, s1, s2) ? "ДА" : "нет");
    }

    printf("\nОшибок вычисления Q: %d\nЖурнал инцидентов:\n", err_total);
    if (inc_total == 0) {
        puts("Инцидентов не обнаружено.");
    } else {
        for (i = 0; i < inc_total; i++) {
            printf("Время %d, тип %d, узлы: [%d] %s, [%d] %s\n",
                log_buf[i].time, log_buf[i].type,
                log_buf[i].first, (log_buf[i].first >= 0) ? tags[log_buf[i].first] : "-",
                log_buf[i].second, (log_buf[i].second >= 0) ? tags[log_buf[i].second] : "-");
        }
    }
    puts("");
}
