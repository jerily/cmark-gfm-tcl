/* Copyright (c) 2026 Neofytos Dimitriou. SPDX-License-Identifier: MIT */
#include "cmark_gfm.h"
#include "markdown_renderer.h"

#include <cstdlib>
#include <cstring>
#include <new>
#include <stdexcept>

namespace {

template<typename RenderFunction>
char *convert(const char *markdown, size_t length, const char **error, RenderFunction render) noexcept {
    if (error != nullptr) {
        *error = nullptr;
    }
    if (markdown == nullptr && length != 0) {
        if (error != nullptr) {
            *error = "markdown must not be NULL when length is nonzero";
        }
        return nullptr;
    }
    const char *message = nullptr;
    try {
        std::string output;
        cmark_gfm::MarkdownError render_error;
        if (render(std::string_view(markdown == nullptr ? "" : markdown, length), output, render_error)) {
            auto *result = static_cast<char *>(std::malloc(output.size() + 1));
            if (result != nullptr) {
                std::memcpy(result, output.c_str(), output.size() + 1);
                return result;
            }
            message = "out of memory while processing markdown";
        } else {
            message = render_error.message;
        }
    } catch (const std::bad_alloc &) {
        message = "out of memory while processing markdown";
    } catch (const std::length_error &) {
        message = "markdown input or output is too large";
    } catch (...) {
        message = "unexpected failure while processing markdown";
    }
    if (error != nullptr) {
        *error = message;
    }
    return nullptr;
}

}  // namespace

extern "C" char *cmark_gfm_render_html(const char *markdown, size_t length, const char **error) {
    return convert(markdown, length, error, cmark_gfm::render_gfm_html);
}

extern "C" char *cmark_gfm_render_html_options(const char *markdown, size_t length, int tables,
                                                const char *images, const char **error) {
    return cmark_gfm_render_html_sourcepos(markdown, length, tables, images, 0, error);
}

extern "C" char *cmark_gfm_render_html_sourcepos(const char *markdown, size_t length, int tables,
                                                 const char *images, int sourcepos, const char **error) {
    return cmark_gfm_render_html_ex(markdown, length, tables, images, sourcepos, 0, error);
}

extern "C" char *cmark_gfm_render_html_ex(const char *markdown, size_t length, int tables,
                                           const char *images, int sourcepos, int keep_rooted,
                                           const char **error) {
    return convert(markdown, length, error, [=](std::string_view input, std::string &output,
                                                cmark_gfm::MarkdownError &failure) {
        return cmark_gfm::render_html(input, output, failure, tables != 0, images ? images : "off",
                                      sourcepos != 0, keep_rooted != 0);
    });
}

extern "C" char *cmark_gfm_normalize_commonmark(const char *markdown, size_t length, const char **error) {
    return convert(markdown, length, error, cmark_gfm::normalize_commonmark);
}

extern "C" void cmark_gfm_free(char *text) {
    std::free(text);
}
