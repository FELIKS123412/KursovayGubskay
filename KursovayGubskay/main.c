#ifdef _MSC_VER
#define _CRT_SECURE_NO_WARNINGS
#endif

#include <stdio.h>
#include <locale.h>
#include "telemetry.h"

int main(void) {
    NodeSeries nodes[NODE_COUNT] = { {"DSK"}, {"NET"}, {"API"} };
    Incident incident_log[INCIDENT_CAP];
    char filename[256];
    int has_data = 0;
    int max_tick = 0;
    int step_k = 3;
    int cmd = -1;
    int scan_rc, new_k, new_ticks, rc, ch;

    setlocale(LC_CTYPE, "RUS");

    puts("Добро пожаловать в систему контроля облачной инфраструктуры (вариант 9)!");
    puts("Программа предназначена для анализа телеметрии узлов DSK, NET и API,");
    puts("расчёта показателя динамики Q[i] = ln(X[i] / X[i - k]) и выявления инцидентов.\n");

    do {
        printf("Режим: %s, отсчетов = %d, шаг k = %d\n",
            has_data ? "данные загружены" : "данных нет", max_tick, step_k);
        puts("1 - Загрузить контрольный набор варианта 9 (17 измерений)");
        puts("2 - Загрузить телеметрию из файла (формат: K,T,X)");
        puts("3 - Ввести данные вручную");
        puts("4 - Задать шаг сравнения k");
        puts("5 - Выполнить расчёт и вывести отчёт");
        puts("0 - Выход");
        printf("> Выберите команду: ");

        scan_rc = scanf("%d", &cmd);
        if (scan_rc == EOF) {
            break;
        }
        if (scan_rc != 1) {
            while ((ch = getchar()) != '\n' && ch != EOF) {}
            cmd = -1;
        }

        switch (cmd) {
        case 1:
            max_tick = fill_variant_preset(nodes);
            has_data = 1;
            puts("\n[OK] Загружен контрольный набор варианта 9:");
            print_raw_series(nodes);
            break;

        case 2:
            printf("\nВведите имя файла (например, telemetry.txt): ");
            if (scanf("%255s", filename) != 1) {
                while ((ch = getchar()) != '\n' && ch != EOF) {}
                puts("[!] Ошибка чтения имени файла.\n");
                break;
            }
            rc = read_file_series(filename, nodes, &new_ticks);
            if (rc == FILE_OK) {
                max_tick = new_ticks;
                has_data = 1;
                printf("[OK] Файл '%s' загружен (отсчетов до %d):\n", filename, max_tick);
                print_raw_series(nodes);
            } else if (rc == FILE_ERR_OPEN) {
                printf("[!] Не удалось открыть файл '%s'.\n\n", filename);
            } else if (rc == FILE_ERR_EMPTY) {
                puts("[!] Файл пуст — записей телеметрии не найдено.\n");
            } else if (rc == FILE_ERR_NODE) {
                puts("[!] Ошибка: в файле обнаружен неизвестный код компонента (ожидаются DSK, NET, API).\n");
            } else if (rc == FILE_ERR_OVERFLOW) {
                printf("[!] Ошибка: превышен лимит замеров на узел (%d).\n\n", SERIES_CAP);
            } else {
                puts("[!] Ошибка формата записи в файле (ожидается K,T,X через запятую).\n");
            }
            break;

        case 3:
            printf("\nВведите число отсчетов (1..%d) и тройки (DSK NET API): ", SERIES_CAP);
            rc = read_manual_series(nodes, &new_ticks);
            if (rc == 1) {
                max_tick = new_ticks;
                has_data = 1;
                printf("[OK] Принято отсчетов: %d.\n\n", max_tick);
            } else if (rc == 0) {
                printf("[!] Ошибка ввода (нужно 1..%d отсчетов и по 3 числа).\n\n", SERIES_CAP);
            } else {
                puts("\n[!] Ввод прерван (EOF).\n");
            }
            break;

        case 4:
            printf("\nВведите шаг k (1..%d): ", SERIES_CAP - 1);
            if (scanf("%d", &new_k) != 1) {
                while ((ch = getchar()) != '\n' && ch != EOF) {}
                puts("[!] Некорректный ввод.\n");
            } else if (new_k < 1 || new_k >= SERIES_CAP) {
                printf("[!] Шаг k должен быть от 1 до %d.\n\n", SERIES_CAP - 1);
            } else {
                step_k = new_k;
                printf("[OK] Установлен шаг k = %d.\n\n", step_k);
            }
            break;

        case 5:
            if (!has_data) {
                puts("\n[!] Сначала загрузите данные (пункт 1, 2 или 3).\n");
            } else {
                analyze_and_report(nodes, max_tick, step_k, incident_log);
            }
            break;

        case 0:
            puts("\nРабота программы завершена.");
            break;

        default:
            puts("\n[!] Неизвестная команда (введите 0..5).\n");
            break;
        }
    } while (cmd != 0);

    return 0;
}
