idf_component_register(SRCS "main.c"
                            "esp_commands.c"
                            "web_server.c"
                            "websocket_handler.c"
                    INCLUDE_DIRS "."
                    REQUIRES "esp_http_server")

