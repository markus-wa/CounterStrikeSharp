#pragma once

#include <ctype.h>

namespace counterstrikesharp {

// Finds one argument among the process's arguments, fed byte by byte as /proc/self/cmdline holds them (each one
// NUL-terminated), so a command line of any length needs no buffer. Ignores case, as the engine's
// CommandLine()->FindParm does.
class ArgumentMatcher
{
  public:
    explicit ArgumentMatcher(const char* name) : m_name(name) {}

    void Feed(char c)
    {
        if (c == '\0')
        {
            m_found = m_found || (m_matched >= 0 && m_name[m_matched] == '\0');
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
    int m_matched = 0;
    bool m_found = false;
};

} // namespace counterstrikesharp
