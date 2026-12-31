#ifndef MODEST_IOT_TEST_ESP_LOG_H
#define MODEST_IOT_TEST_ESP_LOG_H

void fakeEspLog(const char* tag, const char* format, ...);

#define ESP_LOGE(tag, format, ...) fakeEspLog(tag, format, ##__VA_ARGS__)
#define ESP_LOGI(tag, format, ...) fakeEspLog(tag, format, ##__VA_ARGS__)

#endif // MODEST_IOT_TEST_ESP_LOG_H