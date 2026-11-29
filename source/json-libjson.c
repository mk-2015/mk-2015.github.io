/*
 * json-libjson.c
 *
 * Demonstrates parsing and building JSON in C using json-c (<json-c/json.h>),
 * matching the users_and_config.json structure shown in json.html.
 *
 * Note: "libjson" is commonly used informally for json-c on Linux distros
 * (such as Debian/Ubuntu's libjson-c-dev), though standalone C libraries named
 * libjson also exist (such as vincenthz/libjson's callback parser).
 *
 * Build example (Debian / Linux):
 *   gcc -Wall -Wextra -std=c17 source/json-libjson.c -o json-libjson $(pkg-config --cflags --libs json-c)
 */

#include <json-c/json.h>
#include <stdio.h>
#include <stdlib.h>

int main(void) {
    const char *raw_json =
        "{\n"
        "    \"users\": [\n"
        "        {\"name\": \"alice\", \"email\": \"alice.2000@gmail.com\"},\n"
        "        {\"name\": \"bob\", \"email\": \"bob.yeah@yahoo.com\"}\n"
        "    ],\n"
        "    \"config\": {\n"
        "        \"port\": 80,\n"
        "        \"db\": \"db1.company.org\"\n"
        "    }\n"
        "}\n";

    enum json_tokener_error parse_err = json_tokener_success;
    struct json_object *root = json_tokener_parse_verbose(raw_json, &parse_err);
    if (root == NULL) {
        fprintf(stderr, "[ERROR] JSON parse failed: %s\n", json_tokener_error_desc(parse_err));
        return 1;
    }

    /* Read config.port and config.db */
    struct json_object *cfg_obj = NULL;
    if (json_object_object_get_ex(root, "config", &cfg_obj) && json_object_is_type(cfg_obj, json_type_object)) {
        struct json_object *port_obj = NULL;
        struct json_object *db_obj = NULL;

        if (json_object_object_get_ex(cfg_obj, "port", &port_obj)) {
            printf("Config port: %d\n", json_object_get_int(port_obj));
        }
        if (json_object_object_get_ex(cfg_obj, "db", &db_obj)) {
            printf("Config db: %s\n", json_object_get_string(db_obj));
        }
    }

    /* Iterate over users array */
    struct json_object *users_arr = NULL;
    if (json_object_object_get_ex(root, "users", &users_arr) && json_object_is_type(users_arr, json_type_array)) {
        size_t count = json_object_array_length(users_arr);
        for (size_t i = 0; i < count; i++) {
            struct json_object *user_obj = json_object_array_get_idx(users_arr, i);
            struct json_object *name_obj = NULL;
            struct json_object *email_obj = NULL;

            const char *name = "(unknown)";
            const char *email = "(unknown)";

            if (json_object_object_get_ex(user_obj, "name", &name_obj)) {
                name = json_object_get_string(name_obj);
            }
            if (json_object_object_get_ex(user_obj, "email", &email_obj)) {
                email = json_object_get_string(email_obj);
            }

            printf("User[%zu]: %s <%s>\n", i, name, email);
        }
    }

    /* Serialize formatted JSON string */
    const char *pretty = json_object_to_json_string_ext(root, JSON_C_TO_STRING_PRETTY);
    printf("\nSerialized JSON:\n%s\n", pretty);

    /* Release reference count on root object */
    json_object_put(root);
    return 0;
}