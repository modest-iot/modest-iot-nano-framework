#ifndef MODEST_IOT_TEST_ESP_ERR_H
#define MODEST_IOT_TEST_ESP_ERR_H

typedef int esp_err_t;

constexpr esp_err_t ESP_OK = 0;
constexpr esp_err_t ESP_FAIL = -1;
constexpr esp_err_t ESP_ERR_NO_MEM = 0x101;
constexpr esp_err_t ESP_ERR_INVALID_ARG = 0x102;
constexpr esp_err_t ESP_ERR_INVALID_STATE = 0x103;
constexpr esp_err_t ESP_ERR_NOT_SUPPORTED = 0x106;

const char* esp_err_to_name(esp_err_t error);

#endif // MODEST_IOT_TEST_ESP_ERR_H