#pragma once
#include "esp_partition.h"
typedef struct
{
    char version[32];
    char project_name[32];
    char time[16];
    char date[16];
} esp_app_desc_t;
const esp_partition_t *esp_ota_get_running_partition(void);
esp_err_t esp_ota_set_boot_partition(const esp_partition_t *p);
esp_err_t esp_ota_get_partition_description(const esp_partition_t *p, esp_app_desc_t *desc);
