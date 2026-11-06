#ifndef SCRIPT_CONFIG_H
#define SCRIPT_CONFIG_H
 
// configurations only used until first connection with google sheet
// New calibrations are pulled down each time an update is made to the sheet

#if defined(basement)
  const char* room_name = "basement";
  #define USE_DHT_SENSOR
  #define USE_DOOR_SENSOR
  #define USE_LIGHT_SENSORS
  #define USE_MOTION_SENSOR
#elif defined(bonusroom)
  const char* room_name = "bonusroom";
  #define USE_AHT_SENSOR 
  // AHT and door sensors configuration conflict
#else
  #error "Please define either basement or bonusroom as a build flag (e.g., -D bonusroom)"
#endif
 
#endif



