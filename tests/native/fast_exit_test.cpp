#include <doctest.h>

#include <cstdio>
#include <cstdlib>
#include <string>
#include <sys/wait.h>
#include <unistd.h>

#include "core/fast_exit.h"

using namespace counterstrikesharp;

namespace {
int marks; // the pipe's write end in the child

void Before() { (void)!write(marks, "before ", 7); }
void After() { (void)!write(marks, "after ", 6); }

struct Child
{
    int status;
    std::string marks;
    std::string file;
};

// Forks a child that registers an exit handler before InstallFastExit (as tier0's are) and one after (as .NET's are),
// leaves unflushed stdio output in a file, arms the fast exit when asked, and calls exit(7).
Child RunChild(bool arm)
{
    char path[] = "/tmp/fast_exit_testXXXXXX";
    const int fd = mkstemp(path);
    REQUIRE(fd >= 0);
    close(fd);
    int pipeFds[2];
    REQUIRE(pipe(pipeFds) == 0);
    fflush(nullptr); // or the child writes the test runner's buffered output again
    const pid_t pid = fork();
    REQUIRE(pid >= 0);
    if (pid == 0)
    {
        close(pipeFds[0]);
        marks = pipeFds[1];
        FILE* file = fopen(path, "w");
        if (!file || setvbuf(file, nullptr, _IOFBF, 4096) != 0) _exit(100);
        atexit(&Before);
        if (!InstallFastExit() || !InstallFastExit()) _exit(101);
        atexit(&After);
        if (arm) ArmFastExit();
        fputs("buffered", file);
        exit(7);
    }
    close(pipeFds[1]);
    Child child{};
    char buffer[64];
    for (ssize_t n; (n = read(pipeFds[0], buffer, sizeof(buffer))) > 0;)
        child.marks.append(buffer, n);
    close(pipeFds[0]);
    REQUIRE(waitpid(pid, &child.status, 0) == pid);
    if (FILE* file = fopen(path, "r"))
    {
        while (fgets(buffer, sizeof(buffer), file))
            child.file += buffer;
        fclose(file);
    }
    unlink(path);
    return child;
}
} // namespace

TEST_CASE("Armed fast exit: handlers registered later run, earlier ones are skipped, stdio is flushed, the status kept")
{
    const Child child = RunChild(true);
    REQUIRE(WIFEXITED(child.status));
    CHECK(WEXITSTATUS(child.status) == 7);
    CHECK(child.marks == "after ");
    CHECK(child.file == "buffered");
}

TEST_CASE("Unarmed fast exit: exit() runs every handler as without it")
{
    const Child child = RunChild(false);
    REQUIRE(WIFEXITED(child.status));
    CHECK(WEXITSTATUS(child.status) == 7);
    CHECK(child.marks == "after before ");
    CHECK(child.file == "buffered");
}
