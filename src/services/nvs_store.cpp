#include "nvs_store.h"

#include <Preferences.h>
#include <string.h>
#include "config.h"
#include "logger.h"

static Preferences s_prefs;

template <size_t N>
static void loadNonemptyString(const char *key, char (&value)[N]) {
  char tmp[N];
  if (s_prefs.isKey(key) && s_prefs.getString(key, tmp, sizeof(tmp)) > 0 && tmp[0] != '\0') {
    snprintf(value, sizeof(value), "%s", tmp);
  }
}

err_code_t nvs_store_load(app_config_t *cfg) {
  if (cfg == nullptr) {
    return ERR_INVALID_ARG;
  }
  if (!s_prefs.begin(NVS_NAMESPACE, true)) {
    LOG_W("NVS", "只读打开命名空间失败，使用默认配置 (%s)", err_code_to_str(ERR_NVS_OPEN));
    return ERR_NVS_OPEN;
  }

  loadNonemptyString(NVS_KEY_CITY, cfg->city);
  loadNonemptyString(NVS_KEY_LAT, cfg->lat);
  loadNonemptyString(NVS_KEY_LON, cfg->lon);
  const bool has_dim = s_prefs.isKey(NVS_KEY_DIM);
  cfg->is_dim_mode = s_prefs.getBool(NVS_KEY_DIM, DEFAULT_DIM_MODE);
  s_prefs.end();

  LOG_I("NVS", "已加载配置 -> 城市:%s (%s,%s) | 低亮模式:%s | dim键存在:%s",
        cfg->city, cfg->lat, cfg->lon, cfg->is_dim_mode ? "开" : "关", has_dim ? "是" : "否");
  return ERR_OK;
}

template <size_t N>
static bool storedStringMatches(const char *key, const char (&expected)[N]) {
  char stored[N];
  return s_prefs.getString(key, stored, sizeof(stored)) > 0 && strcmp(stored, expected) == 0;
}

err_code_t nvs_store_save(const app_config_t *cfg) {
  if (cfg == nullptr) {
    return ERR_INVALID_ARG;
  }
  if (!s_prefs.begin(NVS_NAMESPACE, false)) {
    LOG_E("NVS", "打开读写命名空间失败 (%s)", err_code_to_str(ERR_NVS_OPEN));
    return ERR_NVS_OPEN;
  }

  const size_t w_city = s_prefs.putString(NVS_KEY_CITY, cfg->city);
  const size_t w_lat = s_prefs.putString(NVS_KEY_LAT, cfg->lat);
  const size_t w_lon = s_prefs.putString(NVS_KEY_LON, cfg->lon);
  const size_t w_dim = s_prefs.putBool(NVS_KEY_DIM, cfg->is_dim_mode);

  if (w_city == 0 || w_lat == 0 || w_lon == 0 || w_dim == 0) {
    const size_t remaining = s_prefs.freeEntries();
    LOG_E("NVS", "写入失败 (%s) city=%u lat=%u lon=%u dim=%u",
          err_code_to_str(ERR_NVS_IO), unsigned(w_city), unsigned(w_lat), unsigned(w_lon), unsigned(w_dim));
    LOG_E("NVS", "剩余条目: %u", unsigned(remaining));
    s_prefs.end();
    return ERR_NVS_IO;
  }
  s_prefs.end();

  if (!s_prefs.begin(NVS_NAMESPACE, true)) {
    LOG_E("NVS", "回读校验失败 (%s)：只读重开失败，目标dim=%d 实际dim=未知",
          err_code_to_str(ERR_NVS_IO), int(cfg->is_dim_mode));
    return ERR_NVS_IO;
  }

  // 反向默认值确保缺失、类型错误或读取失败都无法通过校验。
  const bool stored_dim = s_prefs.getBool(NVS_KEY_DIM, !cfg->is_dim_mode);
  const bool city_ok = storedStringMatches(NVS_KEY_CITY, cfg->city);
  const bool lat_ok = storedStringMatches(NVS_KEY_LAT, cfg->lat);
  const bool lon_ok = storedStringMatches(NVS_KEY_LON, cfg->lon);
  s_prefs.end();

  if (stored_dim != cfg->is_dim_mode || !city_ok || !lat_ok || !lon_ok) {
    LOG_E("NVS", "回读校验失败 (%s) 目标dim=%d 实际dim=%d（读失败时为反向默认值） city匹配=%d lat匹配=%d lon匹配=%d",
          err_code_to_str(ERR_NVS_IO), int(cfg->is_dim_mode), int(stored_dim), int(city_ok), int(lat_ok), int(lon_ok));
    return ERR_NVS_IO;
  }

  LOG_I("NVS", "配置已写入闪存并校验通过 -> 城市:%s (%s,%s) | 低亮模式:%s",
        cfg->city, cfg->lat, cfg->lon, cfg->is_dim_mode ? "开" : "关");
  return ERR_OK;
}
