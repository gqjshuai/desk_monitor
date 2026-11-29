#include "net_portal.h"

#include <WiFi.h>
#include <WiFiManager.h>
#include "config.h"
#include "logger.h"

static_assert(CFG_CITY_BUF_LEN > PORTAL_CITY_MAX_LEN, "City buffer too small");
static_assert(CFG_COORD_BUF_LEN > PORTAL_LAT_MAX_LEN &&
              CFG_COORD_BUF_LEN > PORTAL_LON_MAX_LEN, "Coordinate buffer too small");
static WiFiManagerParameter s_city(NVS_KEY_CITY, "City Name (English)", DEFAULT_CITY, PORTAL_CITY_MAX_LEN);
static WiFiManagerParameter s_lat(NVS_KEY_LAT, "Latitude (e.g. 31.23)", DEFAULT_LAT, PORTAL_LAT_MAX_LEN);
static WiFiManagerParameter s_lon(NVS_KEY_LON, "Longitude (e.g. 121.47)", DEFAULT_LON, PORTAL_LON_MAX_LEN);
static WiFiManager s_wm;
static bool s_should_save_params = false;

static void onSaveParamsCallback() {
  s_should_save_params = true;
}

err_code_t net_portal_init(const app_config_t *cfg) {
  if (cfg == nullptr) {
    return ERR_INVALID_ARG;
  }
  s_wm.setDebugOutput(APP_LOG_LEVEL >= LOG_LEVEL_DEBUG);
  s_city.setValue(cfg->city, PORTAL_CITY_MAX_LEN);
  s_lat.setValue(cfg->lat, PORTAL_LAT_MAX_LEN);
  s_lon.setValue(cfg->lon, PORTAL_LON_MAX_LEN);
  s_wm.addParameter(&s_city);
  s_wm.addParameter(&s_lat);
  s_wm.addParameter(&s_lon);
  s_wm.setSaveConfigCallback(onSaveParamsCallback);
  s_wm.setSaveParamsCallback(onSaveParamsCallback);

  WiFi.mode(WIFI_STA);
  s_wm.setConfigPortalBlocking(false);
  s_wm.setConnectTimeout(WIFI_CONNECT_TIMEOUT_S);
  s_wm.autoConnect(PORTAL_AP_NAME);
  return ERR_OK;
}

void net_portal_process(void) {
  s_wm.process();
}

bool net_portal_consume_saved_params(app_config_t *cfg) {
  if (cfg == nullptr || !s_should_save_params) {
    return false;
  }
  s_should_save_params = false;
  const char *newCity = s_city.getValue();
  const char *newLat = s_lat.getValue();
  const char *newLon = s_lon.getValue();
  if (newCity && *newCity) snprintf(cfg->city, sizeof(cfg->city), "%s", newCity);
  if (newLat && *newLat) snprintf(cfg->lat, sizeof(cfg->lat), "%s", newLat);
  if (newLon && *newLon) snprintf(cfg->lon, sizeof(cfg->lon), "%s", newLon);
  return true;
}

bool net_portal_is_connected(void) {
  return WiFi.status() == WL_CONNECTED;
}

bool net_portal_get_ip_str(char *out_buf, size_t buf_len) {
  if (out_buf == nullptr || buf_len == 0) {
    return false;
  }
  out_buf[0] = '\0';
  if (!net_portal_is_connected()) {
    return false;
  }
  const IPAddress ip = WiFi.localIP();
  const int n = snprintf(out_buf, buf_len, "%u.%u.%u.%u",
                         unsigned(ip[0]), unsigned(ip[1]), unsigned(ip[2]), unsigned(ip[3]));
  if (n < 0 || size_t(n) >= buf_len) {
    out_buf[0] = '\0';
    return false;
  }
  return true;
}

void net_portal_reset_credentials(void) {
  s_wm.resetSettings();
}
