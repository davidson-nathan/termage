import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from tools import check_snippets as checker


class SnippetTests(unittest.TestCase):
    def extract(self, text):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "example.md"
            path.write_text(text, encoding="utf-8")
            return checker.extract_snippets(path)

    def test_metadata_preserves_entire_code_block(self):
        snippets = self.extract(
            "<!-- snippet: epoll platform=linux -->\n"
            "```c\n#include <sys/epoll.h>\n```\n"
        )
        self.assertEqual(snippets, [
            checker.Snippet("epoll", "c", "#include <sys/epoll.h>\n", "linux")
        ])

    def test_legacy_marker_and_portable_snippet(self):
        snippets = self.extract(
            "```c\n/* snippet: old */\nint x;\n```\n"
            "<!-- snippet: portable -->\n```rust\nfn example() {}\n```\n"
        )
        self.assertEqual([s.name for s in snippets], ["old", "portable"])
        self.assertTrue(all(s.platform is None for s in snippets))

    def test_platform_matching(self):
        self.assertTrue(checker.platform_applies(None, "darwin"))
        self.assertTrue(checker.platform_applies("linux", "linux"))
        self.assertFalse(checker.platform_applies("linux", "darwin"))
        self.assertTrue(checker.platform_applies("macos", "darwin"))
        self.assertFalse(checker.platform_applies("macos", "linux"))

    def test_invalid_metadata_fails(self):
        for comment in (
            "<!-- snippet: bad platform=windows -->",
            "<!-- snippet: bad platform= -->",
            "<!-- snippet: bad unknown=value -->",
        ):
            with self.subTest(comment=comment), self.assertRaises(SystemExit):
                self.extract(comment + "\n```c\nint x;\n```\n")

    def test_metadata_must_immediately_precede_fence(self):
        with self.assertRaises(SystemExit):
            self.extract("<!-- snippet: example -->\n\n```c\nint x;\n```\n")

    def test_unsupported_language_fails_even_if_platform_specific(self):
        with self.assertRaises(SystemExit):
            self.extract("<!-- snippet: example platform=linux -->\n```go\n```\n")

    def test_duplicate_names_fail_before_compilation(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "examples.md"
            path.write_text(
                "<!-- snippet: same -->\n```c\nint x;\n```\n"
                "<!-- snippet: same platform=linux -->\n```c\nint y;\n```\n",
                encoding="utf-8",
            )
            with patch.object(checker, "compile_c") as compile_c:
                self.assertEqual(checker.main(["--docs", directory]), 1)
                compile_c.assert_not_called()

    def test_only_applicable_snippets_compile(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "examples.md"
            path.write_text(
                "<!-- snippet: linux platform=linux -->\n```c\nint x;\n```\n"
                "<!-- snippet: mac platform=macos -->\n```c\nint y;\n```\n"
                "<!-- snippet: portable -->\n```c\nint z;\n```\n",
                encoding="utf-8",
            )
            for host, expected in (("linux", ["linux", "portable"]),
                                   ("darwin", ["mac", "portable"])):
                with self.subTest(host=host), patch.object(checker.sys, "platform", host), \
                        patch.object(checker, "compile_c") as compile_c:
                    self.assertEqual(checker.main(["--docs", directory]), 0)
                    self.assertEqual([call.args[0] for call in compile_c.call_args_list], expected)


if __name__ == "__main__":
    unittest.main()
