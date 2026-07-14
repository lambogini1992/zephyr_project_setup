#ifndef T2D_STORAGE_H_
#define T2D_STORAGE_H_

#include <stddef.h>
#include <stdint.h>

int t2d_storage_init(void);
int t2d_storage_append_advertisement(const char *address, int8_t rssi,
				    const uint8_t *data, size_t data_len);
int t2d_storage_save_url(const char *url);
int t2d_storage_stage_update(const char *path);

#endif /* T2D_STORAGE_H_ */
