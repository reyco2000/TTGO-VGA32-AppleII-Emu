set(wifi)
if(WIFI_PROBE)
  set(wifi esp_wifi esp_netif esp_event lwip)
endif()
file(GLOB_RECURSE sources ${CMAKE_CURRENT_LIST_DIR}/../src/*.cpp)
idf_component_register(
  SRCS main.cpp ${sources}
  REQUIRES fabgl fatfs sdmmc esp_driver_sdspi esp_driver_spi esp_driver_gpio esp_driver_gptimer
           nvs_flash app_update esp_partition esp_timer ${wifi})
