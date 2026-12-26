#define _GNU_SOURCE
#include "translator.h"
#include <llama.h>
#include <sys/mman.h>
#include <unistd.h>
#include <errno.h>
#include <string.h>

#define N_CTX 4096

extern const char torjoman_model_start[], torjoman_model_end[];

struct Translator {
    struct llama_model *model;
    struct llama_context *ctx;
    struct llama_sampler *sampler;
    int fd;
};

static gboolean fail(GError **error, const char *msg)
{
    g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_FAILED, msg);
    return FALSE;
}

/* llama.cpp loads from a path, so expose the embedded bytes as a RAM file. */
static int model_to_memfd(void)
{
    int fd = memfd_create("torjoman-model", MFD_CLOEXEC);
    if (fd < 0)
        return -1;
    const char *p = torjoman_model_start;
    while (p < torjoman_model_end) {
        ssize_t n = write(fd, p, (size_t)(torjoman_model_end - p));
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0) {
            close(fd);
            return -1;
        }
        p += n;
    }
    return fd;
}

static bool keep_loading(float progress, void *cancel)
{
    (void)progress;
    return !g_cancellable_is_cancelled(cancel);
}

static gboolean load(Translator *t, GCancellable *cancel, GError **error)
{
    if (t->ctx)
        return TRUE;

    if (!t->model) {
        if (t->fd < 0 && (t->fd = model_to_memfd()) < 0)
            return fail(error, "Not enough memory to unpack the model.");

        char path[64];
        g_snprintf(path, sizeof path, "/proc/self/fd/%d", t->fd);
        struct llama_model_params mp = llama_model_default_params();
        mp.progress_callback = keep_loading;
        mp.progress_callback_user_data = cancel;
        t->model = llama_model_load_from_file(path, mp);
        if (!t->model)
            return fail(error, "Could not load the translation model.");
    }

    struct llama_context_params cp = llama_context_default_params();
    cp.n_ctx = N_CTX;
    cp.n_batch = N_CTX;
    t->ctx = llama_init_from_model(t->model, cp);
    if (!t->ctx)
        return fail(error, "Could not create the inference context.");

    t->sampler = llama_sampler_chain_init(llama_sampler_chain_default_params());
    llama_sampler_chain_add(t->sampler, llama_sampler_init_greedy());
    return TRUE;
}

/* Translate one line and append the result to out. */
static gboolean translate_line(Translator *t, const char *line, GString *out,
                               GCancellable *cancel, GError **error)
{
    const struct llama_vocab *vocab = llama_model_get_vocab(t->model);
    g_autofree char *request = g_strconcat(
        "Translate the following segment into Arabic, "
        "without additional explanation.\n\n", line, NULL);
    struct llama_chat_message msg = { "user", request };
    const char *tmpl = llama_model_chat_template(t->model, NULL);

    int len = llama_chat_apply_template(tmpl, &msg, 1, true, NULL, 0);
    if (len <= 0)
        return fail(error, "The model's chat template is not supported.");
    g_autofree char *prompt = g_malloc(len + 1);
    llama_chat_apply_template(tmpl, &msg, 1, true, prompt, len + 1);

    int n = -llama_tokenize(vocab, prompt, len, NULL, 0, true, true);
    if (n <= 0 || n > N_CTX / 3)
        return fail(error, "A paragraph is too long. Split it into shorter ones.");
    g_autofree llama_token *tokens = g_new(llama_token, n);
    if (llama_tokenize(vocab, prompt, len, tokens, n, true, true) != n)
        return fail(error, "Could not tokenize the text.");

    llama_memory_clear(llama_get_memory(t->ctx), true);
    llama_sampler_reset(t->sampler);

    struct llama_batch batch = llama_batch_get_one(tokens, n);
    llama_token tok;
    for (int used = n; used < N_CTX; used++) {
        if (g_cancellable_set_error_if_cancelled(cancel, error))
            return FALSE;
        if (llama_decode(t->ctx, batch) != 0)
            return fail(error, "Inference failed.");

        tok = llama_sampler_sample(t->sampler, t->ctx, -1);
        if (llama_vocab_is_eog(vocab, tok))
            return TRUE;

        char piece[256];
        int m = llama_token_to_piece(vocab, tok, piece, sizeof piece, 0, false);
        if (m < 0)
            return fail(error, "Could not decode the output.");
        g_string_append_len(out, piece, m);
        batch = llama_batch_get_one(&tok, 1);
    }
    return fail(error, "The translation was too long and was cut off.");
}

char *translator_translate(Translator *t, const char *english,
                           GCancellable *cancel, GError **error)
{
    if (!g_utf8_validate(english, -1, NULL)) {
        fail(error, "The input is not valid UTF-8.");
        return NULL;
    }
    if (!load(t, cancel, error))
        return NULL;

    g_auto(GStrv) lines = g_strsplit(english, "\n", -1);
    g_autoptr(GString) out = g_string_new(NULL);
    for (int i = 0; lines[i]; i++) {
        if (i > 0)
            g_string_append_c(out, '\n');
        g_strstrip(lines[i]);
        if (*lines[i] && !translate_line(t, lines[i], out, cancel, error))
            return NULL;
    }
    if (!g_utf8_validate(out->str, out->len, NULL)) {
        fail(error, "The model produced invalid text.");
        return NULL;
    }
    return g_strdup(out->str);
}

static void quiet_log(enum ggml_log_level level, const char *text, void *data)
{
    (void)data;
    if (level == GGML_LOG_LEVEL_ERROR)
        g_printerr("%s", text);
}

Translator *translator_new(void)
{
    llama_log_set(quiet_log, NULL);
    llama_backend_init();
    Translator *t = g_new0(Translator, 1);
    t->fd = -1;
    return t;
}

void translator_free(Translator *t)
{
    if (t->sampler)
        llama_sampler_free(t->sampler);
    if (t->ctx)
        llama_free(t->ctx);
    if (t->model)
        llama_model_free(t->model);
    if (t->fd >= 0)
        close(t->fd);
    g_free(t);
    llama_backend_free();
}
