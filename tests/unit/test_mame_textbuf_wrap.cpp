// license:BSD-3-Clause
// copyright-holders:Gaz
// MAME's debugger text buffer (mame-textbuf-wrap-carry.patch): a word-wrapped
// line whose tail is carried while the write position wraps to the buffer
// start must start inside the buffer. Before the patch the new line's offset
// went negative, and long spaceless trace lines (hex payloads) then read and
// wrote before the buffer: an intermittent SIGSEGV in errorlog_write_line under
// -debug -log. Built with AddressSanitizer by verify-mame-textbuf-wrap.
#include "textbuf.h"

#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>

namespace {

void feed(text_buffer &text)
{
	for (int i = 0; i < 4000; ++i)
	{
		// Words, then a long spaceless run, as in "... data=0412..." traces.
		std::string line = "trace: event=" + std::to_string(i) + " data=";
		for (int j = 0; j < 30 + (i % 17); ++j)
			line += "abcd ";
		for (int j = 0; j < 40 + (i % 23); ++j)
			line += "0412020000";
		line += '\n';
		text_buffer_print(text, line);
	}
}

} // anonymous namespace

int main()
{
	// A small buffer wraps often; a large one never does and is the reference.
	auto small = text_buffer_alloc(4096, 64);
	auto large = text_buffer_alloc(1 << 24, 1 << 17);
	assert(small && large);
	feed(*small);
	feed(*large);
	u32 const small_lines = text_buffer_num_lines(*small);
	u32 const large_lines = text_buffer_num_lines(*large);
	assert(small_lines > 8);
	for (u32 back = 1; back <= 8; ++back)
	{
		char const *const wrapped = text_buffer_get_seqnum_line(
				*small, text_buffer_line_index_to_seqnum(*small, small_lines - back));
		char const *const reference = text_buffer_get_seqnum_line(
				*large, text_buffer_line_index_to_seqnum(*large, large_lines - back));
		assert(wrapped && reference && !std::strcmp(wrapped, reference));
	}
	std::puts("textbuf word-wrap carry across buffer wrap: OK");
	return 0;
}
