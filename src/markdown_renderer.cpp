/* Extracted from jerily-webserver/apps/markdown-commons.
 * Copyright (c) 2026 Neofytos Dimitriou. SPDX-License-Identifier: MIT */
#include "markdown_renderer.h"

#include <memory>
#include <mutex>

extern "C" {
#include <cmark-gfm.h>
#include <cmark-gfm-core-extensions.h>
}

namespace cmark_gfm {
namespace {

using Parser = std::unique_ptr<cmark_parser, decltype(&cmark_parser_free)>;
using Document = std::unique_ptr<cmark_node, decltype(&cmark_node_free)>;

struct RenderedDeleter {
    void operator()(char *text) const {
        cmark_get_default_mem_allocator()->free(text);
    }
};
using Rendered = std::unique_ptr<char, RenderedDeleter>;

std::string_view trim_ascii(std::string_view text) {
    constexpr std::string_view whitespace = " \t\n\r\f\v";
    const auto begin = text.find_first_not_of(whitespace);
    if (begin == std::string_view::npos) {
        return {};
    }
    return text.substr(begin, text.find_last_not_of(whitespace) - begin + 1);
}

}  // namespace

// Rooted image URLs use literal, unreserved path segments only.
static bool asset_path(std::string_view path) {
    constexpr std::string_view chars =
        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-._~";
    while (!path.empty()) {
        auto slash = path.find('/');
        auto part = path.substr(0, slash);
        if (part.empty() || part == "." || part == ".." ||
            part.find_first_not_of(chars) != std::string_view::npos) return false;
        if (slash == std::string_view::npos) return true;
        path.remove_prefix(slash + 1);
    }
    return false;
}

bool render_gfm_html(std::string_view markdown, std::string &html_out, MarkdownError &error) {
    return render_html(markdown, html_out, error, true, "on");
}

bool render_html(std::string_view markdown, std::string &html_out, MarkdownError &error,
                 bool tables, std::string_view images) {
    return render_html(markdown, html_out, error, tables, images, false);
}

bool render_html(std::string_view markdown, std::string &html_out, MarkdownError &error,
                 bool tables, std::string_view images, bool sourcepos) {
    return render_html(markdown, html_out, error, tables, images, sourcepos, false);
}

bool render_html(std::string_view markdown, std::string &html_out, MarkdownError &error,
                 bool tables, std::string_view images, bool sourcepos, bool keep_rooted) {
    bool rooted = images != "off" && images != "on";
    if (rooted && (images.empty() || images.front() != '/' ||
                   (images != "/" && !asset_path(images.substr(1))))) {
        error.message = "expected -images on, off, or a local URL root such as /media/wiki";
        return false;
    }
    const int options = sourcepos ? CMARK_OPT_SOURCEPOS : CMARK_OPT_DEFAULT;
    // Upstream's registration guard is a plain static int, not a thread guard.
    static std::once_flag registered;
    std::call_once(registered, cmark_gfm_core_extensions_ensure_registered);

    Parser parser(cmark_parser_new(options), cmark_parser_free);
    if (!parser) {
        error.message = "failed to initialize markdown parser";
        return false;
    }
    auto *table = cmark_find_syntax_extension("table");
    if (tables && (table == nullptr || !cmark_parser_attach_syntax_extension(parser.get(), table))) {
        error.message = "failed to enable markdown table extension";
        return false;
    }

    cmark_parser_feed(parser.get(), markdown.empty() ? "" : markdown.data(), markdown.size());
    Document document(cmark_parser_finish(parser.get()), cmark_node_free);
    if (!document) {
        error.message = "failed to parse markdown with GitHub Flavored Markdown";
        return false;
    }
    if (images != "on") {
        std::unique_ptr<cmark_iter, decltype(&cmark_iter_free)> iter(cmark_iter_new(document.get()), cmark_iter_free);
        if (!iter) {
            error.message = "failed to inspect markdown images";
            return false;
        }
        cmark_event_type event;
        while ((event = cmark_iter_next(iter.get())) != CMARK_EVENT_DONE) {
            auto *node = cmark_iter_get_node(iter.get());
            if (event != CMARK_EVENT_EXIT || cmark_node_get_type(node) != CMARK_NODE_IMAGE) continue;
            const char *url = cmark_node_get_url(node);
            if (rooted && keep_rooted && url && url[0] == '/') {
                const std::string_view path(url);
                if ((images == "/" || (path.size() > images.size() && path[images.size()] == '/' &&
                                       path.substr(0, images.size()) == images)) &&
                    asset_path(path.substr(1))) continue;
            }
            if (rooted && url && asset_path(url)) {
                std::string source(images);
                if (source.back() != '/') source += '/';
                source += url;
                if (!cmark_node_set_url(node, source.c_str())) {
                    error.message = "failed to set markdown image URL";
                    return false;
                }
            } else {
                cmark_node_unlink(node);
                cmark_node_free(node);
            }
        }
    }
    Rendered rendered(cmark_render_html(document.get(), options,
                                       cmark_parser_get_syntax_extensions(parser.get())));
    if (!rendered) {
        error.message = "failed to render markdown with GitHub Flavored Markdown";
        return false;
    }
    html_out = rendered.get();
    error.message = nullptr;
    return true;
}

bool normalize_commonmark(std::string_view markdown, std::string &markdown_out, MarkdownError &error) {
    const auto trimmed = trim_ascii(markdown);
    if (trimmed.empty()) {
        markdown_out.clear();
        error.message = nullptr;
        return true;
    }
    Document document(cmark_parse_document(trimmed.data(), trimmed.size(),
                                          CMARK_OPT_DEFAULT | CMARK_OPT_VALIDATE_UTF8),
                      cmark_node_free);
    if (!document) {
        error.message = "failed to parse markdown as CommonMark";
        return false;
    }
    Rendered rendered(cmark_render_commonmark(document.get(), CMARK_OPT_DEFAULT, 0));
    if (!rendered) {
        error.message = "failed to normalize markdown as CommonMark";
        return false;
    }
    const auto normalized = trim_ascii(rendered.get());
    markdown_out = normalized.empty() ? trimmed : normalized;
    error.message = nullptr;
    return true;
}

}  // namespace cmark_gfm
