#pragma once

#include <ctype.h>
#include <stddef.h>

namespace counterstrikesharp {

// Finds one argument among the process's arguments, fed byte by byte as /proc/self/cmdline holds them (each one
// NUL-terminated), so a command line of any length needs no buffer. Ignores case, as the engine's
// CommandLine()->FindParm does. Given a value buffer, also keeps the argument after the first match, as
// CommandLine()->ParmValue reads it (truncated to fit); without one, the buffer keeps what it held (the default).
class ArgumentMatcher
{
  public:
    explicit ArgumentMatcher(const char* name, char* value = nullptr, size_t size = 0) : m_name(name), m_value(value), m_size(size) {}

    void Feed(char c)
    {
        if (m_capturing)
        {
            if (c == '\0')
            {
                m_value[m_length] = '\0';
                m_capturing = false;
            }
            else if (m_length + 1 < m_size)
                m_value[m_length++] = c;
        }
        else if (c == '\0')
        {
            const bool match = m_matched >= 0 && m_name[m_matched] == '\0';
            m_capturing = match && !m_found && m_size > 0;
            m_found = m_found || match;
            m_matched = 0;
        }
        else if (m_matched >= 0 && tolower(static_cast<unsigned char>(c)) == tolower(static_cast<unsigned char>(m_name[m_matched])))
            m_matched++;
        else
            m_matched = -1; // this argument differs; wait for the next one
    }

    bool Found() const { return m_found; }

  private:
    const char* m_name;
    char* m_value;
    size_t m_size, m_length = 0;
    int m_matched = 0;
    bool m_found = false, m_capturing = false;
};

} // namespace counterstrikesharp
