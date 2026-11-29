/*
 * Губский Данил Максимович, группа бОТИ-261
 */

/*
 * Файл - программа контроля облачной инфраструктуры (вариант 9, этап 2).
 * Хранит телеметрию узлов DSK, NET и API в массивах структур, вычисляет
 * показатель Q[i] = ln(X[i] / X[i-k]) для настраиваемого шага k,
 * проверяет ошибки вычислений, выявляет локальные аномалии и инциденты.
 */

#ifdef _MSC_VER
#define _CRT_SECURE_NO_WARNINGS
#endif

#include <stdio.h>
#include <locale.h>
#include <math.h>

#define SERIES_CAP 100              /* максимум замеров на один узел */
#define INCIDENT_CAP 100            /* максимум записей в журнале инцидентов */
#define INITIAL_STEP_K 3            /* шаг сравнения по умолчанию */
#define ZERO_EPS 1e-6f              /* порог проверки деления на ноль */
#define INCIDENT_MAJORITY 1         /* код инцидента: большинство узлов */

#define NODE_DSK 0                  /* индекс узла DSK */
#define NODE_NET 1                  /* индекс узла NET */
#define NODE_API 2                  /* индекс узла API */
#define NODE_COUNT 3                /* количество контролируемых узлов */
#define NODE_NONE (-1)              /* индекс отсутствующего узла */

#define CALC_VALID 0                /* расчет Q выполнен успешно */
#define CALC_NO_PREV 1              /* пропуск: недостаточно предыстории */
#define CALC_ZERO_DIV 2             /* ошибка: деление на ноль */
#define CALC_BAD_ARG 3              /* ошибка: аргумент ln <= 0 */
#define CALC_NAN_VAL 4              /* ошибка: нечисловое значение */

#define NODE_OK 0                   /* состояние: НОРМА */
#define NODE_ANOMALY 1              /* состояние: АНОМАЛИЯ */
#define NODE_FAULT (-1)             /* состояние: ОШИБКА вычислений */
#define NODE_MISSING (-2)           /* данные на отсчете отсутствуют */

#define SRC_EMPTY 0                 /* данные еще не загружены */
#define SRC_VARIANT9 1              /* контрольный набор варианта 9 */
#define SRC_MANUAL 2                /* ручной ввод с клавиатуры */

#define STEP_INVALID 0              /* недопустимое значение шага k */
#define STEP_OK 1                   /* шаг k корректен */
#define STEP_WARN_NO_HIST 2         /* предупреждение: k >= длины ряда */
#define STEP_WARN_SHORT 3           /* предупреждение: ряд короче k + 3 */

#define CMD_EXIT 0                  /* команда меню: выход */
#define CMD_SET_K 1                 /* команда меню: задать шаг k */
#define CMD_LOAD_PRESET 2           /* команда меню: набор варианта 9 */
#define CMD_MANUAL_INPUT 3          /* команда меню: ручной ввод */
#define CMD_RUN_ANALYSIS 4          /* команда меню: расчет и отчет */
#define CMD_SHOW_INCIDENTS 5        /* команда меню: журнал инцидентов */
#define CMD_SHOW_RAW 6              /* команда меню: исходные ряды */
#define CMD_INVALID (-1)            /* неизвестная команда */

/* Структура одного замера телеметрии и результата его анализа */
typedef struct {
    int tick;                       /* номер отсчета времени */
    float value;                    /* измеренное значение X */
    float q;                        /* вычисленный показатель Q */
    int code;                       /* код результата расчета (CALC_*) */
    int status;                     /* состояние измерения (NODE_*) */
} Sample;

/* Структура временного ряда одного узла инфраструктуры */
typedef struct {
    const char* tag;                /* строковое имя узла */
    Sample items[SERIES_CAP];       /* массив измерений узла */
    int len;                        /* текущее число измерений */
} NodeSeries;

/* Структура записи журнала инцидентов (вариант 9) */
typedef struct {
    int time;                       /* номер отсчета инцидента */
    int type;                       /* тип инцидента */
    int first;                      /* индекс первого проблемного узла */
    int second;                     /* индекс второго проблемного узла */
} Incident;

/* Очищает буфер ввода до конца строки; ничего не возвращает. */
void clear_stdin_line(void);

/* Инициализирует массив узлов DSK/NET/API; ничего не возвращает. */
void init_nodes(NodeSeries nodes[NODE_COUNT]);

/* Загружает 17 замеров варианта 9 в nodes; возвращает число отсчетов (5). */
int fill_variant_preset(NodeSeries nodes[NODE_COUNT]);

/* Добавляет замер отсчета tick для трех узлов; возвращает 1 при успехе, иначе 0. */
int record_telemetry_tick(NodeSeries nodes[NODE_COUNT], int tick,
    float v_dsk, float v_net, float v_api);

/* Проверяет шаг candidate с учетом длин рядов; возвращает код STEP_*. */
int validate_step_k(int candidate, const NodeSeries nodes[NODE_COUNT], int has_data);

/* Вычисляет Q = ln(curr/prev) в *out_q с защитой от /0 и ln<=0; возвращает CALC_*. */
int evaluate_log_ratio(float curr_val, float prev_val, float* out_q);

/* Классифицирует элемент pos по правилу локальной аномалии; возвращает NODE_*. */
int classify_sample(const Sample items[], int pos, int len);

/* Выполняет двухпроходный расчет ряда узла; возвращает число ошибок формулы. */
int process_node_series(NodeSeries* series, int step_k);

/* Определяет сводное состояние узла на отсчете tick; возвращает NODE_*. */
int node_status_at_tick(const NodeSeries* series, int tick);

/* Проверяет правило большинства (>= 2 из 3 узлов в аномалии); возвращает 1 или 0. */
int majority_rule(int dsk_st, int net_st, int api_st);

/* Собирает инциденты за 1..max_tick в log_buf; возвращает число инцидентов. */
int detect_incidents(const NodeSeries nodes[NODE_COUNT], int max_tick,
    Incident log_buf[]);

/* Запускает анализ по всем узлам и заполняет *out_inc_total и *out_err_total. */
void run_analysis(NodeSeries nodes[NODE_COUNT], int max_tick, int step_k,
    Incident log_buf[], int* out_inc_total, int* out_err_total);

/* Возвращает текстовое название статуса NODE_*; принимает код статуса st. */
const char* status_caption(int st);

/* Возвращает имя узла ("DSK", "NET", "API" или "-") по его индексу id. */
const char* node_tag_by_id(int id);

/* Выводит панель режима и меню команд; принимает src, max_tick, step_k, analyzed. */
void render_menu(int src, int max_tick, int step_k, int analyzed);

/* Печатает загруженные исходные ряды телеметрии по массиву nodes. */
void render_raw_series(const NodeSeries nodes[NODE_COUNT]);

/* Печатает таблицу расчетов Q и статусов для одного узла series при шаге step_k. */
void render_node_table(const NodeSeries* series, int step_k);

/* Печатает журнал инцидентов log_buf длины inc_total в табличном виде. */
void render_incident_table(const Incident log_buf[], int inc_total);

/* Выводит полный отчет анализа (таблицы узлов, сводку по отсчетам, ошибки, журнал). */
void render_analysis_report(const NodeSeries nodes[NODE_COUNT], int max_tick,
    int step_k, const Incident log_buf[], int inc_total, int err_total);

/*
 * Назначение: точка входа, интерактивное меню настройки режима и запуска анализа.
 * Возврат: 0 при нормальном завершении программы.
 */
int main(void) {
    NodeSeries nodes[NODE_COUNT];       /* ряды измерений узлов */
    NodeSeries draft[NODE_COUNT];       /* временный буфер ручного ввода */
    Incident incident_log[INCIDENT_CAP]; /* журнал инцидентов */
    int source = SRC_EMPTY;             /* текущий источник данных */
    int max_tick = 0;                   /* число отсчетов */
    int step_k = INITIAL_STEP_K;        /* шаг сравнения k */
    int analyzed = 0;                   /* флаг выполненного расчета */
    int inc_total = 0;                  /* число найденных инцидентов */
    int err_total = 0;                  /* число ошибок вычисления */
    int cmd = CMD_INVALID;              /* выбранный пункт меню */
    int scan_rc, idx, new_k, k_status, count, input_ok;
    float v_dsk, v_net, v_api;

    setlocale(LC_CTYPE, "RUS");
    init_nodes(nodes);

    puts("====================================================================");
    puts("  СИСТЕМА МОНИТОРИНГА ОБЛАЧНОЙ ИНФРАСТРУКТУРЫ  |  Вариант 9 (КТ2)");
    puts("  Узлы: DSK / NET / API   |   Формула: Q[i] = ln(X[i] / X[i - k])");
    puts("====================================================================\n");

    do {
        render_menu(source, max_tick, step_k, analyzed);
        printf("> Выберите команду: ");
        scan_rc = scanf("%d", &cmd);
        if (scan_rc == EOF) {
            puts("\nВходной поток закрыт. Выход из программы.");
            break;
        }
        if (scan_rc != 1) {
            clear_stdin_line();
            cmd = CMD_INVALID;
        }

        switch (cmd) {
        case CMD_SET_K:
            printf("\nТекущий шаг сравнения: k = %d\n", step_k);
            printf("Введите новый шаг k (1..%d): ", SERIES_CAP - 1);
            if (scanf("%d", &new_k) != 1) {
                clear_stdin_line();
                printf("[!] Недопустимое значение k. Оставлено k = %d.\n\n", step_k);
                break;
            }
            k_status = validate_step_k(new_k, nodes, source != SRC_EMPTY);
            if (k_status == STEP_INVALID) {
                printf("[!] Шаг k должен быть от 1 до %d. Оставлено k = %d.\n\n",
                    SERIES_CAP - 1, step_k);
                break;
            }
            step_k = new_k;
            analyzed = 0;
            printf("[OK] Установлен шаг сравнения k = %d.\n", step_k);
            if (k_status == STEP_WARN_NO_HIST) {
                puts("     Внимание: при текущем k ни для одной пары не хватит предыстории.");
            } else if (k_status == STEP_WARN_SHORT) {
                printf("     Внимание: для локальных аномалий нужно не менее %d замеров.\n",
                    step_k + 3);
            }
            puts("");
            break;

        case CMD_LOAD_PRESET:
            max_tick = fill_variant_preset(nodes);
            source = SRC_VARIANT9;
            analyzed = 0;
            printf("\n[OK] Загружен набор варианта 9 (%d отсчетов, %d измерений).\n",
                max_tick, nodes[NODE_DSK].len + nodes[NODE_NET].len + nodes[NODE_API].len);
            render_raw_series(nodes);
            break;

        case CMD_MANUAL_INPUT:
            printf("\nВведите число отсчетов (1..%d): ", SERIES_CAP);
            if (scanf("%d", &count) != 1 || count < 1 || count > SERIES_CAP) {
                clear_stdin_line();
                printf("[!] Ошибка: нужно целое число от 1 до %d.\n\n", SERIES_CAP);
                break;
            }
            init_nodes(draft);
            idx = 0;
            input_ok = 1;
            while (idx < count) {
                printf("  Отсчет #%d -> введите DSK NET API через пробел: ", idx + 1);
                scan_rc = scanf("%f %f %f", &v_dsk, &v_net, &v_api);
                if (scan_rc == EOF) {
                    puts("\n[!] Ввод прерван (конец потока).\n");
                    input_ok = 0;
                    break;
                }
                if (scan_rc != 3 || !record_telemetry_tick(draft, idx + 1, v_dsk, v_net, v_api)) {
                    clear_stdin_line();
                    puts("  [!] Некорректный формат. Повторите ввод трех чисел.");
                    continue;
                }
                idx++;
            }
            if (input_ok) {
                for (idx = 0; idx < NODE_COUNT; idx++) {
                    nodes[idx] = draft[idx];
                }
                max_tick = count;
                source = SRC_MANUAL;
                analyzed = 0;
                printf("\n[OK] Принято отсчетов с клавиатуры: %d.\n", max_tick);
                render_raw_series(nodes);
            }
            break;

        case CMD_RUN_ANALYSIS:
            if (source == SRC_EMPTY) {
                puts("\n[!] Сначала загрузите набор [2] или введите данные [3].\n");
                break;
            }
            run_analysis(nodes, max_tick, step_k, incident_log, &inc_total, &err_total);
            analyzed = 1;
            render_analysis_report(nodes, max_tick, step_k, incident_log, inc_total, err_total);
            break;

        case CMD_SHOW_INCIDENTS:
            if (source == SRC_EMPTY) {
                puts("\n[!] Данные телеметрии еще не загружены.\n");
            } else if (!analyzed) {
                puts("\n[!] Расчет еще не выполнялся. Выберите пункт [4].\n");
            } else {
                render_incident_table(incident_log, inc_total);
                puts("");
            }
            break;

        case CMD_SHOW_RAW:
            if (source == SRC_EMPTY) {
                puts("\n[!] Исходные ряды пусты. Выберите пункт [2] или [3].\n");
            } else {
                render_raw_series(nodes);
            }
            break;

        case CMD_EXIT:
            puts("\nРабота программы завершена.");
            break;

        default:
            puts("\n[!] Неизвестная команда. Введите цифру от 0 до 6.\n");
            break;
        }
    } while (cmd != CMD_EXIT);

    return 0;
}

/*
 * Назначение: очистка остатка некорректной строки в потоке ввода.
 */
void clear_stdin_line(void) {
    int ch;
    while ((ch = getchar()) != '\n' && ch != EOF) {
    }
}

/*
 * Назначение: начальное обнуление массивов замеров и имен узлов.
 * Параметры: nodes - массив структур NodeSeries размера NODE_COUNT.
 */
void init_nodes(NodeSeries nodes[NODE_COUNT]) {
    const char* tags[NODE_COUNT] = { "DSK", "NET", "API" };
    int idx, j;

    for (idx = 0; idx < NODE_COUNT; idx++) {
        nodes[idx].tag = tags[idx];
        nodes[idx].len = 0;
        for (j = 0; j < SERIES_CAP; j++) {
            nodes[idx].items[j].tick = 0;
            nodes[idx].items[j].value = 0.0f;
            nodes[idx].items[j].q = 0.0f;
            nodes[idx].items[j].code = CALC_NO_PREV;
            nodes[idx].items[j].status = NODE_OK;
        }
    }
}

/*
 * Назначение: загрузка всех 17 измерений контрольного набора варианта 9.
 * Параметры: nodes - массив рядов для заполнения (упорядочено по отсчетам 1..5).
 * Возврат: максимальный номер отсчета (5).
 */
int fill_variant_preset(NodeSeries nodes[NODE_COUNT]) {
    const int dsk_t[7] = { 1, 2, 2, 3, 4, 4, 5 };
    const float dsk_v[7] = { 45.5f, 48.3f, 46.0f, 46.5f, 47.0f, 49.3f, 52.9f };
    const int net_t[5] = { 1, 2, 3, 4, 5 };
    const float net_v[5] = { 55.6f, 53.6f, 57.0f, 55.0f, 53.0f };
    const int api_t[5] = { 1, 2, 3, 4, 5 };
    const float api_v[5] = { 33.9f, 33.1f, 32.4f, 31.6f, 30.9f };
    int i;

    init_nodes(nodes);
    nodes[NODE_DSK].len = 7;
    for (i = 0; i < 7; i++) {
        nodes[NODE_DSK].items[i].tick = dsk_t[i];
        nodes[NODE_DSK].items[i].value = dsk_v[i];
    }
    nodes[NODE_NET].len = 5;
    nodes[NODE_API].len = 5;
    for (i = 0; i < 5; i++) {
        nodes[NODE_NET].items[i].tick = net_t[i];
        nodes[NODE_NET].items[i].value = net_v[i];
        nodes[NODE_API].items[i].tick = api_t[i];
        nodes[NODE_API].items[i].value = api_v[i];
    }
    return 5;
}

/*
 * Назначение: проверка и добавление одного отсчета tick для всех трех узлов.
 * Параметры: nodes - массив рядов; tick - номер отсчета; v_dsk, v_net, v_api - замеры.
 * Возврат: 1 при успешном добавлении, 0 при ошибке границ или NaN/Inf.
 */
int record_telemetry_tick(NodeSeries nodes[NODE_COUNT], int tick,
    float v_dsk, float v_net, float v_api) {
    float vals[NODE_COUNT];
    int i;

    if (tick < 1) {
        return 0;
    }
    vals[NODE_DSK] = v_dsk;
    vals[NODE_NET] = v_net;
    vals[NODE_API] = v_api;

    for (i = 0; i < NODE_COUNT; i++) {
        if (nodes[i].len >= SERIES_CAP || !isfinite(vals[i])) {
            return 0;
        }
    }
    for (i = 0; i < NODE_COUNT; i++) {
        nodes[i].items[nodes[i].len].tick = tick;
        nodes[i].items[nodes[i].len].value = vals[i];
        nodes[i].len++;
    }
    return 1;
}

/*
 * Назначение: валидация шага сравнения k и проверка достаточности данных.
 * Параметры: candidate - новый шаг k; nodes - текущие ряды; has_data - флаг данных.
 * Возврат: код STEP_INVALID, STEP_OK, STEP_WARN_NO_HIST или STEP_WARN_SHORT.
 */
int validate_step_k(int candidate, const NodeSeries nodes[NODE_COUNT], int has_data) {
    int max_len = 0;
    int i;

    if (candidate < 1 || candidate >= SERIES_CAP) {
        return STEP_INVALID;
    }
    if (!has_data) {
        return STEP_OK;
    }
    for (i = 0; i < NODE_COUNT; i++) {
        if (nodes[i].len > max_len) {
            max_len = nodes[i].len;
        }
    }
    if (candidate >= max_len) {
        return STEP_WARN_NO_HIST;
    }
    return (max_len < candidate + 3) ? STEP_WARN_SHORT : STEP_OK;
}

/*
 * Назначение: безопасное вычисление Q = ln(curr_val / prev_val).
 * Параметры: curr_val - X[i]; prev_val - X[i-k]; out_q - указатель результата.
 * Возврат: CALC_VALID при успехе, иначе CALC_ZERO_DIV, CALC_BAD_ARG или CALC_NAN_VAL.
 */
int evaluate_log_ratio(float curr_val, float prev_val, float* out_q) {
    float ratio, res;

    *out_q = 0.0f;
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

/*
 * Назначение: оценка состояния измерения по правилу локальной аномалии.
 * Параметры: items - массив замеров; pos - индекс элемента; len - длина ряда.
 * Возврат: NODE_ANOMALY при Q[i] > Q[i-1] и Q[i] > Q[i+1], NODE_FAULT или NODE_OK.
 */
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
    if (pos == 0 || pos == len - 1) {
        return NODE_OK;
    }
    if (items[pos - 1].code != CALC_VALID || items[pos + 1].code != CALC_VALID) {
        return NODE_OK;
    }
    if (items[pos].q > items[pos - 1].q && items[pos].q > items[pos + 1].q) {
        return NODE_ANOMALY;
    }
    return NODE_OK;
}

/*
 * Назначение: двухпроходный расчет показателей Q и статусов одного узла.
 * Параметры: series - ряд узла; step_k - шаг сравнения k.
 * Возврат: количество ошибок вычисления формулы Q.
 */
int process_node_series(NodeSeries* series, int step_k) {
    int i;
    int faults = 0;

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

/*
 * Назначение: агрегированное состояние узла на отсчете tick.
 * Параметры: series - ряд узла; tick - номер отсчета.
 * Возврат: NODE_ANOMALY, NODE_FAULT, NODE_OK или NODE_MISSING.
 */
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

/*
 * Назначение: логическая проверка правила инцидента большинства.
 * Параметры: dsk_st, net_st, api_st - состояния трех узлов на отсчете.
 * Возврат: 1, если большинство присутствующих узлов в аномалии, иначе 0.
 */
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

/*
 * Назначение: поиск инцидентов по отсчетам 1..max_tick и заполнение журнала.
 * Параметры: nodes - массив рядов; max_tick - число отсчетов; log_buf - буфер Incident.
 * Возврат: количество обнаруженных инцидентов.
 */
int detect_incidents(const NodeSeries nodes[NODE_COUNT], int max_tick, Incident log_buf[]) {
    int tick, id, first_id, second_id, total = 0;
    int st[NODE_COUNT];

    for (tick = 1; tick <= max_tick && total < INCIDENT_CAP; tick++) {
        for (id = 0; id < NODE_COUNT; id++) {
            st[id] = node_status_at_tick(&nodes[id], tick);
        }
        if (majority_rule(st[NODE_DSK], st[NODE_NET], st[NODE_API])) {
            first_id = NODE_NONE;
            second_id = NODE_NONE;
            for (id = 0; id < NODE_COUNT; id++) {
                if (st[id] == NODE_ANOMALY) {
                    if (first_id == NODE_NONE) {
                        first_id = id;
                    } else if (second_id == NODE_NONE) {
                        second_id = id;
                    }
                }
            }
            log_buf[total].time = tick;
            log_buf[total].type = INCIDENT_MAJORITY;
            log_buf[total].first = first_id;
            log_buf[total].second = second_id;
            total++;
        }
    }
    return total;
}

/*
 * Назначение: полный цикл расчета показателей, статусов и инцидентов по всем узлам.
 * Параметры: nodes - ряды; max_tick - отсчеты; step_k - шаг k;
 *            log_buf - журнал; out_inc_total - число инцидентов; out_err_total - ошибки.
 */
void run_analysis(NodeSeries nodes[NODE_COUNT], int max_tick, int step_k,
    Incident log_buf[], int* out_inc_total, int* out_err_total) {
    int idx, err_sum = 0;

    for (idx = 0; idx < NODE_COUNT; idx++) {
        err_sum += process_node_series(&nodes[idx], step_k);
    }
    *out_err_total = err_sum;
    *out_inc_total = detect_incidents(nodes, max_tick, log_buf);
}

/*
 * Назначение: текстовое представление статуса узла.
 * Параметры: st - код состояния NODE_*.
 * Возврат: строковая константа с названием состояния.
 */
const char* status_caption(int st) {
    if (st == NODE_ANOMALY) {
        return "АНОМАЛИЯ";
    }
    if (st == NODE_FAULT) {
        return "ОШИБКА";
    }
    return (st == NODE_MISSING) ? "нет данных" : "НОРМА";
}

/*
 * Назначение: строковое имя узла по числовому индексу.
 * Параметры: id - индекс узла (0..2).
 * Возврат: "DSK", "NET", "API" или "-".
 */
const char* node_tag_by_id(int id) {
    if (id == NODE_DSK) {
        return "DSK";
    }
    if (id == NODE_NET) {
        return "NET";
    }
    return (id == NODE_API) ? "API" : "-";
}

/*
 * Назначение: вывод панели текущего режима и списка команд меню.
 * Параметры: src - источник данных; max_tick - число отсчетов; step_k - шаг k; analyzed - статус.
 */
void render_menu(int src, int max_tick, int step_k, int analyzed) {
    const char* src_name = "не выбран";

    if (src == SRC_VARIANT9) {
        src_name = "вариант 9";
    } else if (src == SRC_MANUAL) {
        src_name = "ручной ввод";
    }
    puts("+------------------------------------------------------------------+");
    printf("| Источник: %-11s | Отсчетов: %-3d | Шаг k = %-2d | %-11s |\n",
        src_name, max_tick, step_k, analyzed ? "рассчитано" : "не расч.");
    puts("+------------------------------------------------------------------+");
    puts("  [1] Задать шаг сравнения k");
    puts("  [2] Загрузить контрольный набор варианта 9 (17 измерений)");
    puts("  [3] Ввести данные вручную с клавиатуры");
    puts("  [4] Запустить анализ динамики и вывести отчет");
    puts("  [5] Показать журнал инцидентов");
    puts("  [6] Показать загруженные исходные ряды");
    puts("  [0] Выход из программы");
}

/*
 * Назначение: вывод загруженных исходных рядов по всем трем узлам.
 * Параметры: nodes - массив рядов узлов.
 */
void render_raw_series(const NodeSeries nodes[NODE_COUNT]) {
    int idx, j;

    puts("\n+------------------------------------------------------------------+");
    puts("|                  ИСХОДНЫЕ ДАННЫЕ ТЕЛЕМЕТРИИ                      |");
    puts("+------------------------------------------------------------------+");
    for (idx = 0; idx < NODE_COUNT; idx++) {
        printf("  %s (%d изм.): ", nodes[idx].tag, nodes[idx].len);
        for (j = 0; j < nodes[idx].len; j++) {
            printf("[t=%d: %.2f] ", nodes[idx].items[j].tick, nodes[idx].items[j].value);
        }
        puts("");
    }
    puts("");
}

/*
 * Назначение: печать таблицы расчетов Q[i] и статусов для одного узла.
 * Параметры: series - ряд узла; step_k - шаг сравнения k.
 */
void render_node_table(const NodeSeries* series, int step_k) {
    int i;

    printf("\n  Узел %s (измерений: %d):\n", series->tag, series->len);
    puts("  +----+-------+----------+----------+----------------+----------+");
    puts("  | No | Время |   X[i]   |  X[i-k]  |      Q[i]      |  Статус  |");
    puts("  +----+-------+----------+----------+----------------+----------+");
    for (i = 0; i < series->len; i++) {
        printf("  | %-2d |  %-4d | %8.2f | ", i + 1, series->items[i].tick, series->items[i].value);
        if (i < step_k) {
            printf("   ---   | ");
        } else {
            printf("%8.2f | ", series->items[i - step_k].value);
        }
        if (series->items[i].code == CALC_NO_PREV) {
            printf("%-14s | ", "--- (i < k)");
        } else if (series->items[i].code == CALC_ZERO_DIV) {
            printf("%-14s | ", "ОШИБКА (/0)");
        } else if (series->items[i].code == CALC_BAD_ARG) {
            printf("%-14s | ", "ОШИБКА (ln<=0)");
        } else if (series->items[i].code == CALC_NAN_VAL) {
            printf("%-14s | ", "ОШИБКА (NaN)");
        } else {
            printf("%+14.5f | ", series->items[i].q);
        }
        printf("%-8s |\n", status_caption(series->items[i].status));
    }
    puts("  +----+-------+----------+----------+----------------+----------+");
}

/*
 * Назначение: печать журнала инцидентов в табличном виде.
 * Параметры: log_buf - массив инцидентов; inc_total - число инцидентов.
 */
void render_incident_table(const Incident log_buf[], int inc_total) {
    int i;

    puts("\n  Журнал инцидентов (правило большинства: >= 2 из 3 узлов в АНОМАЛИЯ):");
    if (inc_total == 0) {
        puts("  -> Инцидентов не зарегистрировано.");
        return;
    }
    puts("  +-------+-----+--------------+--------------+");
    puts("  | Время | Тип |    first     |    second    |");
    puts("  +-------+-----+--------------+--------------+");
    for (i = 0; i < inc_total; i++) {
        printf("  |  %-4d |  %-2d | [%d] %-8s | [%d] %-8s |\n",
            log_buf[i].time, log_buf[i].type,
            log_buf[i].first, node_tag_by_id(log_buf[i].first),
            log_buf[i].second, node_tag_by_id(log_buf[i].second));
    }
    puts("  +-------+-----+--------------+--------------+");
}

/*
 * Назначение: печать полного отчета по анализу (узлы, сводка по отсчетам, ошибки, журнал).
 * Параметры: nodes - ряды; max_tick - отсчеты; step_k - шаг k;
 *            log_buf - журнал; inc_total - число инцидентов; err_total - ошибки.
 */
void render_analysis_report(const NodeSeries nodes[NODE_COUNT], int max_tick,
    int step_k, const Incident log_buf[], int inc_total, int err_total) {
    int idx, t, s0, s1, s2;

    puts("\n====================================================================");
    printf("  ОТЧЕТ ПО АНАЛИЗУ ДИНАМИКИ  (отсчетов: %d, шаг сравнения k = %d)\n",
        max_tick, step_k);
    puts("====================================================================");
    for (idx = 0; idx < NODE_COUNT; idx++) {
        render_node_table(&nodes[idx], step_k);
    }

    puts("\n  Сводка состояний по отсчетам:");
    puts("  +-------+----------+----------+----------+----------+");
    puts("  | Время |   DSK    |   NET    |   API    | Инцидент |");
    puts("  +-------+----------+----------+----------+----------+");
    for (t = 1; t <= max_tick; t++) {
        s0 = node_status_at_tick(&nodes[NODE_DSK], t);
        s1 = node_status_at_tick(&nodes[NODE_NET], t);
        s2 = node_status_at_tick(&nodes[NODE_API], t);
        printf("  |  %-4d | %-8s | %-8s | %-8s |   %-6s |\n",
            t, status_caption(s0), status_caption(s1), status_caption(s2),
            majority_rule(s0, s1, s2) ? "ДА" : "нет");
    }
    puts("  +-------+----------+----------+----------+----------+");
    printf("\n  Всего ошибок вычисления формулы Q: %d\n", err_total);
    render_incident_table(log_buf, inc_total);
    puts("");
}
