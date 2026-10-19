# Vendored copy of espressif/usb_device_uvc 1.3.1 (Apache-2.0, esp-iot-solution).
# Changes from upstream, needed for PlatformIO's ESP-IDF builder:
# - usb_descriptors.c is added to TinyUSB as PRIVATE instead of PUBLIC, so it
#   is compiled once rather than once per consuming target.
# - Version macros set here instead of via the cmake_utilities component.
if(${IDF_VERSION_MAJOR} LESS 6)
    set(usb_requires usb)
else()
    set(usb_requires esp_hw_support)
endif()

idf_component_register(SRCS usb_device_uvc.c
                    INCLUDE_DIRS "include"
                    REQUIRES ${usb_requires} esp_timer)

target_compile_definitions(${COMPONENT_LIB} PRIVATE
    USB_DEVICE_UVC_VER_MAJOR=1 USB_DEVICE_UVC_VER_MINOR=3 USB_DEVICE_UVC_VER_PATCH=1)

idf_component_get_property(tusb_lib espressif__tinyusb COMPONENT_LIB)

target_include_directories(${tusb_lib} PUBLIC "${COMPONENT_DIR}/tusb")
target_sources(${tusb_lib} PRIVATE "${COMPONENT_DIR}/tusb/usb_descriptors.c")
