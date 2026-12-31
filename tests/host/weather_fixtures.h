#ifndef NOMI_TEST_WEATHER_FIXTURES_H
#define NOMI_TEST_WEATHER_FIXTURES_H

#define EPOCH_2026_12_31_18_15_LOCAL 1798712100LL
#define EPOCH_2026_12_31_18_00_LOCAL 1798711200LL

#define WEATHER_OPEN_METEO_OK \
    "{\"latitude\":31.247803,\"longitude\":121.5," \
    "\"utc_offset_seconds\":28800,\"timezone\":\"Asia/Shanghai\"," \
    "\"current\":{\"time\":\"2026-12-31T18:15\"," \
    "\"temperature_2m\":7.2,\"relative_humidity_2m\":83," \
    "\"weather_code\":3,\"wind_speed_10m\":17.8," \
    "\"wind_direction_10m\":336}," \
    "\"daily\":{\"time\":[\"2026-12-31\"]," \
    "\"temperature_2m_max\":[12.2],\"temperature_2m_min\":[3.7]}}"

#define WEATHER_OPEN_METEO_MINIMAL \
    "{\"current\":{\"temperature_2m\":7.2,\"weather_code\":3}}"

#define WEATHER_OPEN_METEO_ZERO \
    "{\"utc_offset_seconds\":28800,\"current\":{" \
    "\"time\":\"2026-12-31T18:15\",\"temperature_2m\":7.2," \
    "\"relative_humidity_2m\":0,\"weather_code\":3," \
    "\"wind_speed_10m\":0,\"wind_direction_10m\":0}}"

#define WEATHER_TENCENT_OK \
    "{\"status\":200,\"message\":\"OK\",\"data\":{" \
    "\"observe\":{\"degree\":\"7\",\"humidity\":\"75\"," \
    "\"weather\":\"阴\",\"weather_code\":\"02\"," \
    "\"wind_power\":\"4-5\",\"wind_direction_name\":\"南风\"," \
    "\"update_time\":\"202612311800\"}," \
    "\"forecast_24h\":{\"0\":{\"day_weather\":\"阴\"," \
    "\"day_weather_code\":\"02\",\"min_degree\":\"6\"," \
    "\"max_degree\":\"12\",\"time\":\"2026-12-31\"}}}}"

#define WEATHER_GEOCODE_OK \
    "{\"principalSubdivision\":\"测试省\",\"city\":\"测试市\"," \
    "\"locality\":\"测试区\"}"

#define WEATHER_GEOCODE_CITY_FALLBACK \
    "{\"principalSubdivision\":\"测试省\",\"city\":\"\",\"locality\":\"测试区\"}"

#define WEATHER_GEOCODE_PROVINCE_FALLBACK \
    "{\"principalSubdivision\":\"\",\"city\":\"测试市\",\"locality\":\"测试区\"}"

#define WEATHER_GEOCODE_EMPTY \
    "{\"principalSubdivision\":\"\",\"city\":\"\",\"locality\":\"\"}"

#define WEATHER_IP_GEOLOCATION_ZH \
    "{\"success\":true,\"ip\":\"203.0.113.5\",\"city\":\"深圳\"," \
    "\"region\":\"广东省\",\"country\":\"中国\"," \
    "\"latitude\":22.5455444,\"longitude\":114.0682947}"

#define WEATHER_IP_GEOLOCATION_REGION_ONLY \
    "{\"success\":true,\"city\":\"\",\"region\":\"广东省\"," \
    "\"country\":\"中国\",\"latitude\":23.1291,\"longitude\":113.2644}"

#define WEATHER_IP_GEOLOCATION_SUCCESS_FALSE \
    "{\"success\":false,\"message\":\"Invalid IP address\"," \
    "\"latitude\":22.5,\"longitude\":114.0,\"city\":\"深圳\"}"

#define WEATHER_IP_GEOLOCATION_BAD_COORDS \
    "{\"success\":true,\"latitude\":91.0,\"longitude\":114.0,\"city\":\"深圳\"}"

#define WEATHER_IP_GEOLOCATION_SHANGHAI \
    "{\"success\":true,\"city\":\"上海\",\"region\":\"上海市\"," \
    "\"country\":\"中国\",\"latitude\":31.2304,\"longitude\":121.4737}"

#define WEATHER_CACHE_AUTO_OK \
    "{\"format\":\"nomi.weather-cache\",\"format_version\":1," \
    "\"auto_location\":true,\"provider\":\"open_meteo\"," \
    "\"location\":{\"latitude\":31.2304,\"longitude\":121.4737," \
    "\"name\":\"上海\"},\"fetched_at\":1767225600," \
    "\"valid_until\":1767227400,\"condition\":\"clear\"," \
    "\"provider_condition_code\":0,\"temperature_c\":18.0}"

#define WEATHER_CACHE_OK \
    "{\"format\":\"nomi.weather-cache\",\"format_version\":1," \
    "\"provider\":\"tencent\",\"location\":{\"latitude\":31.2304," \
    "\"longitude\":121.4737,\"name\":\"测试市\"}," \
    "\"fetched_at\":1767225600,\"observed_at\":1767222000," \
    "\"valid_until\":1767227400,\"condition\":\"cloudy\"," \
    "\"provider_condition_code\":101,\"temperature_c\":20.5," \
    "\"temp_min_c\":18.0,\"temp_max_c\":23.0,\"humidity_pct\":65," \
    "\"wind_speed_kmh\":12.0,\"wind_direction_deg\":90}"

#endif
