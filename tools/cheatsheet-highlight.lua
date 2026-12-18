-- AI-authored Pandoc filter: use the website's tokens while retaining Pandoc's
-- section layout for print. The helper returns escaped HTML, not raw source.
local function highlighted(language, text)
  return pandoc.pipe(os.getenv("BENDER_CHEATSHEET_BIN"),
    {"--no-jit", os.getenv("BENDER_CHEATSHEET_HIGHLIGHTER"), language}, text)
end

function CodeBlock(block)
  local language = block.classes[1] or ""
  return pandoc.RawBlock("html",
    "<pre><code>" .. highlighted(language, block.text) .. "</code></pre>")
end

function Code(code)
  return pandoc.RawInline("html", "<code>" .. highlighted("bender", code.text) .. "</code>")
end
