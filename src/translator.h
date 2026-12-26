#pragma once
#include <gio/gio.h>

typedef struct Translator Translator;

Translator *translator_new(void);
void translator_free(Translator *t);

/* Blocking: call from a worker thread, one call at a time.
 * Returns UTF-8 Arabic owned by the caller (release with g_free),
 * or NULL with *error set. */
char *translator_translate(Translator *t, const char *english,
                           GCancellable *cancel, GError **error);
