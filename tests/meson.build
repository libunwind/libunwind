sh = find_program('/bin/sh', 'sh', native: true)

# check-namespace.sh reads the built libraries with nm rather than running
# them, so it wants the nm that goes with the host compiler.  In a cross build
# that is whatever the cross file names in [binaries]; with no entry there this
# finds the build machine's nm, and the test skips itself if that nm cannot
# read the libraries.
nm = find_program('nm', required: false)

# check-namespace.sh tells C libraries apart by configure's target_os, e.g.
# linux-gnu or linux-musl, while Meson reports only the kernel.
_check_nms_os = target_machine.system()
if _check_nms_os == 'linux' and cc.get_define('__GLIBC__', prefix: '#include <features.h>') != ''
    _check_nms_os = 'linux-gnu'
endif

_check_nms = configure_file(
    output: 'check-namespace.sh',
    input: 'check-namespace.sh.in',
    configuration: {
        'host_arch': archnames.get(
            host_machine.cpu_family(),
            host_machine.cpu_family(),
        ),
        'arch': archnames[target_machine.cpu_family()],
        'target_os': _check_nms_os,
        'NM': nm.found() ? nm.full_path() : 'nm',
        'CONFIG_WEAK_BACKTRACE_TRUE': get_option('weak_backtrace') ? '' : '# ',
        'enable_cxx_exceptions': support_cxx_exceptions ? 'yes' : 'no',
        'enable_debug_frame': cfg.has('CONFIG_DEBUG_FRAME') ? 'yes' : 'no',
    },
)

# Prevent tail-call elimination so caller frames stay on the stack for
# backtrace assertions. Autotools applies this via AM_CFLAGS in
# tests/Makefile.am; in Meson scope to tests only via libc_deps augmentation.
_args = cc.get_supported_arguments('-fno-optimize-sibling-calls')
libc_deps = [libc_deps, declare_dependency(compile_args: _args)]
_inc = [internal_inc, include_directories('../src')]
_opts = ['debug=true']
_env = {'UNW_DEBUG_LEVEL': '4'}

if host_machine.system() != 'windows'
    _exe = executable(
        'test-proc-info',
        'test-proc-info.c',
        link_with: libunwind_generic_lib,
        include_directories: _inc,
        dependencies: [libc_deps],
        override_options: _opts,
    )
    test(_exe.name(), _exe, env: _env)

    _exe = executable(
        'test-strerror',
        'test-strerror.c',
        link_with: libunwind_generic_lib,
        include_directories: _inc,
        dependencies: [libc_deps],
        override_options: _opts,
    )
    test(_exe.name(), _exe, env: _env)

    _exe = executable(
        'test-eh-frame-hdr-sdata8',
        'test-eh-frame-hdr-sdata8.c',
        include_directories: _inc,
        dependencies: [libc_deps],
        override_options: _opts,
    )
    test(_exe.name(), _exe, env: _env)

    _exe = executable(
        'test-eh-frame-hdr-fde-count',
        'test-eh-frame-hdr-fde-count.c',
        include_directories: _inc,
        dependencies: [libc_deps],
        override_options: _opts,
    )
    test(_exe.name(), _exe, env: _env)

    # lzma_dep/zlib_dep are occasionally resolved to a shared object with no
    # matching static archive (e.g. Ubuntu's liblzma-dev/zlib1g-dev), which
    # -static can't link against. Probe for that instead of assuming it works.
    if not unw_remote_only and cc.links(
        'int main(void) { return 0; }',
        args: ['-static'],
        dependencies: [libc_deps, lzma_dep, zlib_dep],
        name: 'fully static linking',
    )
        _exe = executable(
            'test-static-link',
            'test-static-link-loc.c',
            'test-static-link-gen.c',
            link_with: [libunwind_internal_lib, libunwind_internal_local_lib],
            link_args: ['-static', '-Wl,--allow-multiple-definition'],
            include_directories: _inc,
            dependencies: [libc_deps],
            override_options: _opts,
        )
        test(_exe.name(), _exe, env: _env)
    endif
endif

_test_ptrace = disabler()
if build_ptrace
    _test_ptrace = executable(
        'test-ptrace',
        'test-ptrace.c',
        link_with: [libunwind_ptrace_lib, libunwind_generic_lib],
        include_directories: _inc,
        dependencies: [libc_deps],
        override_options: _opts,
    )
endif

if not unw_remote_only
    test(
        'check-namespace.sh',
        sh,
        args: [_check_nms, '-v'],
        depends: [libunwind_lib, libunwind_generic_lib],
        env: {
            'LIBUNWIND': libunwind_lib.full_path(),
            'LIBUNWIND_GENERIC': libunwind_generic_lib.full_path(),
        },
    )

    _exe = executable(
        'Gtest-bt',
        'Gtest-bt.c',
        'ident.c',
        link_with: [libunwind_generic_lib, libunwind_lib],
        include_directories: _inc,
        dependencies: [libc_deps],
        override_options: _opts,
    )
    test(_exe.name(), _exe, env: _env)

    _exe = executable(
        'Ltest-bt',
        'Ltest-bt.c',
        'ident.c',
        link_with: libunwind_lib,
        include_directories: _inc,
        dependencies: [libc_deps],
        override_options: _opts,
    )
    test(_exe.name(), _exe, env: _env)

    _exe = executable(
        'Gtest-init',
        'Gtest-init.cxx',
        link_with: [libunwind_generic_lib, libunwind_lib],
        include_directories: _inc,
        dependencies: [libc_deps],
        override_options: _opts,
    )
    test(_exe.name(), _exe, env: _env)

    _exe = executable(
        'Ltest-init',
        'Ltest-init.cxx',
        link_with: libunwind_lib,
        include_directories: _inc,
        dependencies: [libc_deps],
        override_options: _opts,
    )
    test(_exe.name(), _exe, env: _env)

    _exe = executable(
        'Gtest-concurrent',
        'Gtest-concurrent.c',
        link_with: [libunwind_generic_lib, libunwind_lib],
        include_directories: _inc,
        dependencies: [libc_deps, threads_dep],
        override_options: _opts,
    )
    test(_exe.name(), _exe, env: _env)

    _exe = executable(
        'Ltest-concurrent',
        'Ltest-concurrent.c',
        link_with: libunwind_lib,
        include_directories: _inc,
        dependencies: [libc_deps, threads_dep],
        override_options: _opts,
    )
    test(_exe.name(), _exe, env: _env)

    _exe = executable(
        'Gtest-sig-context',
        'Gtest-sig-context.c',
        link_with: libunwind_generic_lib,
        include_directories: _inc,
        dependencies: [libc_deps],
        override_options: _opts,
    )
    test(_exe.name(), _exe, env: _env)

    _exe = executable(
        'Ltest-sig-context',
        'Ltest-sig-context.c',
        link_with: libunwind_lib,
        include_directories: _inc,
        dependencies: [libc_deps],
        override_options: _opts,
    )
    test(_exe.name(), _exe, env: _env)

    _exe = executable(
        'Gtest-trace',
        'Gtest-trace.c',
        'ident.c',
        link_with: [libunwind_generic_lib, libunwind_lib],
        include_directories: _inc,
        dependencies: [libc_deps],
        override_options: _opts,
    )
    test(_exe.name(), _exe, env: _env)

    _exe = executable(
        'Ltest-trace',
        'Ltest-trace.c',
        'ident.c',
        link_with: libunwind_lib,
        include_directories: _inc,
        dependencies: [libc_deps],
        override_options: _opts,
    )
    test(_exe.name(), _exe, env: _env)

    _exe = executable(
        'Gtest-get_proc_name',
        'Gtest-get_proc_name.c',
        link_with: [libunwind_generic_lib, libunwind_lib],
        include_directories: _inc,
        dependencies: [libc_deps],
        override_options: _opts,
    )
    test(_exe.name(), _exe, env: _env)

    _exe = executable(
        'test-dwarf-leb128',
        'test-dwarf-leb128.c',
        include_directories: _inc,
        link_with: libunwind_internal_local_lib,
        dependencies: [libc_deps],
        override_options: _opts,
    )
    test(_exe.name(), _exe, env: _env)

    _exe = executable(
        'test-debuglink',
        'test-debuglink.c',
        link_with: libunwind_lib,
        include_directories: _inc,
        dependencies: [libc_deps],
        override_options: _opts,
    )
    # run-debuglink strips and runs the program it is given, so it only works
    # in a native build.
    if not meson.is_cross_build()
        test(
            'run-debuglink',
            sh,
            args: [files('run-debuglink'), _exe],
            env: _env,
        )
    endif

    if target_machine.cpu_family() != 'ia64'
        _exe = executable(
            'test-dwarf-encoded-pointer',
            'test-dwarf-encoded-pointer.c',
            link_with: libunwind_internal_local_lib,
            include_directories: _inc,
            dependencies: [libc_deps],
            override_options: _opts,
        )
        test(_exe.name(), _exe, env: _env)
    endif

    # x86_64 and s390x only validate memory addresses while unwinding when
    # conservative checks are enabled, so the test can only pass there in that
    # configuration.  Every other arch validates unconditionally.
    if cfg.has('CONSERVATIVE_CHECKS') or target_machine.cpu_family() not in [
        'x86_64',
        's390x',
    ]
        _exe = executable(
            'Ltest-mem-validate',
            'Ltest-mem-validate.c',
            link_with: [libunwind_generic_lib, libunwind_lib],
            include_directories: _inc,
            dependencies: [libc_deps],
            override_options: _opts,
        )
        test(_exe.name(), _exe, env: _env)

        _exe = executable(
            'Ltest-mem-validate-fd-leak',
            'Ltest-mem-validate-fd-leak.c',
            link_with: libunwind_lib,
            include_directories: _inc,
            dependencies: [libc_deps, threads_dep],
            override_options: _opts,
        )
        test(_exe.name(), _exe, env: _env)
    endif

    _exe = executable(
        'test-async-sig',
        'test-async-sig.c',
        link_with: libunwind_lib,
        include_directories: _inc,
        dependencies: [libc_deps, threads_dep],
        override_options: _opts,
    )
    test(
        _exe.name(),
        _exe,
        env: _env,
    )

    _exe = executable(
        'test-flush-cache',
        'test-flush-cache.c',
        link_with: libunwind_lib,
        include_directories: _inc,
        dependencies: [libc_deps],
        override_options: _opts,
    )
    test(_exe.name(), _exe, env: _env)

    _exe = executable(
        'test-init-remote',
        'test-init-remote.c',
        link_with: [libunwind_generic_lib, libunwind_lib],
        include_directories: _inc,
        dependencies: [libc_deps],
        override_options: _opts,
    )
    test(_exe.name(), _exe, env: _env)

    _exe = executable(
        'test-iterate-phdr-reentry',
        'test-iterate-phdr-reentry.c',
        link_with: libunwind_lib,
        include_directories: _inc,
        dependencies: [libc_deps, threads_dep],
        override_options: _opts,
    )
    test(_exe.name(), _exe, env: _env)

    _exe = executable(
        'test-iterate-phdr-cache-null',
        'test-iterate-phdr-cache-null.c',
        link_with: libunwind_lib,
        include_directories: _inc,
        dependencies: [libc_deps, threads_dep],
        override_options: _opts,
    )
    test(_exe.name(), _exe, env: _env)

    _exe = executable(
        'Ltest-sig-first-insn',
        'Ltest-sig-first-insn.c',
        link_with: libunwind_lib,
        include_directories: _inc,
        dependencies: [libc_deps],
        override_options: _opts,
    )
    test(_exe.name(), _exe, env: _env)

    _exe = executable(
        'test-getcontext-gp',
        'test-getcontext-gp.c',
        link_with: [libunwind_generic_lib, libunwind_lib],
        link_args: ['-Wl,-z,lazy'],
        include_directories: _inc,
        dependencies: [libc_deps],
        override_options: _opts,
    )
    test(_exe.name(), _exe, env: _env)

    _exe = executable(
        'test-mem',
        'test-mem.c',
        link_with: [libunwind_generic_lib, libunwind_lib],
        include_directories: _inc,
        dependencies: [libc_deps],
        override_options: _opts,
    )
    test(_exe.name(), _exe, env: _env)

    _exe = executable(
        'test-reg-state',
        'test-reg-state.c',
        link_with: [libunwind_generic_lib, libunwind_lib],
        include_directories: _inc,
        dependencies: [libc_deps],
        override_options: _opts,
    )
    test(_exe.name(), _exe, env: _env)

    _exe = executable(
        'Ltest-varargs',
        'Ltest-varargs.c',
        link_with: libunwind_lib,
        include_directories: _inc,
        dependencies: [libc_deps],
        override_options: _opts,
    )
    test(_exe.name(), _exe, env: _env)

    _exe = executable(
        'Ltest-nomalloc',
        'Ltest-nomalloc.c',
        link_with: libunwind_lib,
        include_directories: _inc,
        dependencies: [libc_deps, dl_dep],
        override_options: _opts,
    )
    test(_exe.name(), _exe, env: _env)

    _exe = executable(
        'Ltest-nocalloc',
        'Ltest-nocalloc.c',
        link_with: libunwind_lib,
        include_directories: _inc,
        dependencies: [libc_deps, dl_dep, threads_dep],
        override_options: _opts,
    )
    test(_exe.name(), _exe, env: _env)

    _exe = executable(
        'Lrs-race',
        'Lrs-race.c',
        link_with: libunwind_lib,
        include_directories: _inc,
        dependencies: [libc_deps, threads_dep],
        override_options: _opts,
    )
    test(_exe.name(), _exe, env: _env, timeout: 120)

    _exe = executable(
        'Gperf-simple',
        'Gperf-simple.c',
        link_with: [libunwind_generic_lib, libunwind_lib],
        include_directories: _inc,
        dependencies: [libc_deps],
        override_options: _opts,
    )
    benchmark(_exe.name(), _exe)

    _exe = executable(
        'Lperf-simple',
        'Lperf-simple.c',
        link_with: libunwind_lib,
        include_directories: _inc,
        dependencies: [libc_deps],
        override_options: _opts,
    )
    benchmark(_exe.name(), _exe)

    _exe = executable(
        'Gperf-trace',
        'Gperf-trace.c',
        link_with: [libunwind_generic_lib, libunwind_lib],
        include_directories: _inc,
        dependencies: [libc_deps],
        override_options: _opts,
    )
    benchmark(_exe.name(), _exe)

    _exe = executable(
        'Lperf-trace',
        'Lperf-trace.c',
        link_with: libunwind_lib,
        include_directories: _inc,
        dependencies: [libc_deps],
        override_options: _opts,
    )
    benchmark(_exe.name(), _exe)

    if target_machine.cpu_family() == 'ia64'
        _exe = executable(
            'Gia64-test-stack',
            'Gia64-test-stack.c',
            'ia64-test-stack-asm.S',
            link_with: [libunwind_generic_lib, libunwind_lib],
            include_directories: _inc,
            dependencies: [libc_deps],
            override_options: _opts,
        )
        test(_exe.name(), _exe, env: _env)

        _exe = executable(
            'Lia64-test-stack',
            'Lia64-test-stack.c',
            'ia64-test-stack-asm.S',
            link_with: libunwind_lib,
            include_directories: _inc,
            dependencies: [libc_deps],
            override_options: _opts,
        )
        test(_exe.name(), _exe, env: _env)

        _exe = executable(
            'Gia64-test-nat',
            'Gia64-test-nat.c',
            'ia64-test-nat-asm.S',
            link_with: [libunwind_generic_lib, libunwind_lib],
            include_directories: _inc,
            dependencies: [libc_deps],
            override_options: _opts,
        )
        test(_exe.name(), _exe, env: _env)

        _exe = executable(
            'Lia64-test-nat',
            'Lia64-test-nat.c',
            'ia64-test-nat-asm.S',
            link_with: libunwind_lib,
            include_directories: _inc,
            dependencies: [libc_deps],
            override_options: _opts,
        )
        test(_exe.name(), _exe, env: _env)

        _exe = executable(
            'Gia64-test-rbs',
            'Gia64-test-rbs.c',
            'ia64-test-rbs-asm.S',
            link_with: [libunwind_generic_lib, libunwind_lib],
            include_directories: _inc,
            dependencies: [libc_deps],
            override_options: _opts,
        )
        test(_exe.name(), _exe, env: _env)

        _exe = executable(
            'Lia64-test-rbs',
            'Lia64-test-rbs.c',
            'ia64-test-rbs-asm.S',
            link_with: libunwind_lib,
            include_directories: _inc,
            dependencies: [libc_deps],
            override_options: _opts,
        )
        test(_exe.name(), _exe, env: _env)

        _exe = executable(
            'Gia64-test-readonly',
            'Gia64-test-readonly.c',
            'ia64-test-readonly-asm.S',
            link_with: [libunwind_generic_lib, libunwind_lib],
            include_directories: _inc,
            dependencies: [libc_deps],
            override_options: _opts,
        )
        test(_exe.name(), _exe, env: _env)

        _exe = executable(
            'Lia64-test-readonly',
            'Lia64-test-readonly.c',
            'ia64-test-readonly-asm.S',
            link_with: libunwind_lib,
            include_directories: _inc,
            dependencies: [libc_deps],
            override_options: _opts,
        )
        test(_exe.name(), _exe, env: _env)

        _exe = executable(
            'ia64-test-setjmp',
            'ia64-test-setjmp.c',
            link_with: libunwind_setjmp_lib,
            include_directories: _inc,
            dependencies: [libc_deps],
            override_options: _opts,
        )
        test(_exe.name(), _exe, env: _env)

        _exe = executable(
            'ia64-test-sig',
            'ia64-test-sig.c',
            link_with: [libunwind_generic_lib, libunwind_lib],
            include_directories: _inc,
            dependencies: [libc_deps],
            override_options: _opts,
        )
        test(_exe.name(), _exe, env: _env)

        _exe = executable(
            'Gtest-dyn1',
            'Gtest-dyn1.c',
            'flush-cache.S',
            link_with: [libunwind_generic_lib, libunwind_lib],
            include_directories: _inc,
            dependencies: [libc_deps],
            override_options: _opts,
        )
        test(_exe.name(), _exe, env: _env)

        _exe = executable(
            'Ltest-dyn1',
            'Ltest-dyn1.c',
            'flush-cache.S',
            link_with: libunwind_lib,
            include_directories: _inc,
            dependencies: [libc_deps],
            override_options: _opts,
        )
        test(_exe.name(), _exe, env: _env)

        _exe = executable(
            'ia64-test-dyn1',
            'ia64-test-dyn1.c',
            'ia64-dyn-asm.S',
            'flush-cache.S',
            link_with: [libunwind_generic_lib, libunwind_lib],
            include_directories: _inc,
            dependencies: libc_deps,
            override_options: _opts,
        )
        test('run-ia64-test-dyn1', _test_ptrace, args: ['-t', _exe], env: _env)
    endif

    _exe = executable(
        'Ltest-init-local-signal',
        'Ltest-init-local-signal.c',
        'Ltest-init-local-signal-lib.c',
        link_with: [libunwind_generic_lib, libunwind_lib],
        include_directories: _inc,
        dependencies: [libc_deps],
        override_options: _opts,
    )
    test(
        _exe.name(),
        _exe,
        env: _env,
    )

    if target_machine.cpu_family() in ['arm', 'parisc', 'ppc', 'x86', 'sh4']
        _exe = executable(
            'test-elf32-gnu-hash',
            'test-elf32-gnu-hash.c',
            link_with: libunwind_internal_lib,
            include_directories: _inc,
            dependencies: [libc_deps],
            override_options: _opts,
        )
        test(_exe.name(), _exe, env: _env)

        _exe = executable(
            'test-elf32-find-section',
            'test-elf32-find-section.c',
            link_with: libunwind_internal_local_lib,
            include_directories: _inc,
            dependencies: [libc_deps],
            override_options: _opts,
        )
        test(_exe.name(), _exe, env: _env)

        _exe = executable(
            'test-elf32-dynamic-symtab',
            'test-elf32-dynamic-symtab.c',
            link_with: libunwind_internal_local_lib,
            include_directories: _inc,
            dependencies: [libc_deps],
            override_options: _opts,
        )
        test(_exe.name(), _exe, env: _env)
    elif target_machine.cpu_family() in [
        'aarch64',
        'alpha',
        'ia64',
        'ppc64',
        'x86_64',
        's390x',
        'sparc64',
    ]
        _exe = executable(
            'test-elf64-gnu-hash',
            'test-elf64-gnu-hash.c',
            link_with: libunwind_internal_lib,
            include_directories: _inc,
            dependencies: [libc_deps],
            override_options: _opts,
        )
        test(_exe.name(), _exe, env: _env)

        _exe = executable(
            'test-elf64-find-section',
            'test-elf64-find-section.c',
            link_with: libunwind_internal_local_lib,
            include_directories: _inc,
            dependencies: [libc_deps],
            override_options: _opts,
        )
        test(_exe.name(), _exe, env: _env)

        _exe = executable(
            'test-elf64-dynamic-symtab',
            'test-elf64-dynamic-symtab.c',
            link_with: libunwind_internal_local_lib,
            include_directories: _inc,
            dependencies: [libc_deps],
            override_options: _opts,
        )
        test(_exe.name(), _exe, env: _env)
    endif

    if target_machine.cpu_family() == 'ppc64'
        _exe = executable(
            'ppc64-test-plt',
            'ppc64-test-plt.c',
            link_with: [libunwind_generic_lib],
            include_directories: _inc,
            dependencies: [libc_deps],
            override_options: _opts,
        )
        test(_exe.name(), _exe, env: _env)

        _exe = executable(
            'ppc64-test-altivec',
            'ppc64-test-altivec.c',
            'ppc64-test-altivec-utils.c',
            c_args: ['-maltivec'],
            link_with: [libunwind_generic_lib, libunwind_lib],
            include_directories: _inc,
            dependencies: [libc_deps],
            override_options: _opts,
        )
        test(_exe.name(), _exe, env: _env)
    elif target_machine.cpu_family() == 'x86_64'
        _exe = executable(
            'Gx64-test-dwarf-expressions',
            'Gx64-test-dwarf-expressions.c',
            'x64-test-dwarf-expressions.S',
            link_with: [libunwind_generic_lib, libunwind_lib],
            include_directories: _inc,
            dependencies: [libc_deps],
            override_options: _opts,
        )
        test(_exe.name(), _exe, env: _env)

        _exe = executable(
            'Lx64-test-dwarf-expressions',
            'Lx64-test-dwarf-expressions.c',
            'x64-test-dwarf-expressions.S',
            link_with: libunwind_lib,
            include_directories: _inc,
            dependencies: [libc_deps],
            override_options: _opts,
        )
        test(_exe.name(), _exe, env: _env)

        _exe = executable(
            'x64-unwind-badjmp-signal-frame',
            'x64-unwind-badjmp-signal-frame.c',
            link_with: [libunwind_generic_lib, libunwind_lib],
            include_directories: _inc,
            dependencies: [libc_deps],
            override_options: _opts,
        )
        test(_exe.name(), _exe, env: _env)

        _exe = executable(
            'x64-test-rbp-fallback',
            'x64-test-rbp-fallback.c',
            'x64-test-rbp-fallback-asm.S',
            c_args: ['-DUNW_LOCAL_ONLY'],
            link_with: libunwind_lib,
            include_directories: _inc,
            dependencies: [libc_deps],
            override_options: _opts,
        )
        test(_exe.name(), _exe, env: _env)
    elif target_machine.cpu_family() == 'aarch64'
        _exe = executable(
            'aarch64-test-plt',
            'aarch64-test-plt.c',
            link_with: libunwind_generic_lib,
            include_directories: _inc,
            dependencies: [libc_deps],
            override_options: _opts,
        )
        test(_exe.name(), _exe, env: _env)

        _exe = executable(
            'Laarch64-test-frame-record',
            'aarch64-test-frame-record.c',
            c_args: ['-DUNW_LOCAL_ONLY'],
            link_with: libunwind_internal_local_lib,
            link_args: ['-Wl,--allow-multiple-definition'],
            include_directories: _inc,
            dependencies: [libc_deps],
            override_options: _opts,
        )
        test(_exe.name(), _exe, env: _env)

        _exe = executable(
            'Gaarch64-test-frame-record',
            'aarch64-test-frame-record.c',
            link_with: libunwind_internal_lib,
            link_args: ['-Wl,--allow-multiple-definition'],
            include_directories: _inc,
            dependencies: [libc_deps],
            override_options: _opts,
        )
        test(_exe.name(), _exe, env: _env)

        _exe = executable(
            'Laarch64-test-frame-size',
            'aarch64-test-frame-size.c',
            c_args: ['-DUNW_LOCAL_ONLY'],
            link_with: libunwind_internal_local_lib,
            link_args: ['-Wl,--allow-multiple-definition'],
            include_directories: _inc,
            dependencies: [libc_deps],
            override_options: _opts,
        )
        test(_exe.name(), _exe, env: _env)

        _exe = executable(
            'Gaarch64-test-frame-size',
            'aarch64-test-frame-size.c',
            link_with: libunwind_internal_lib,
            link_args: ['-Wl,--allow-multiple-definition'],
            include_directories: _inc,
            dependencies: [libc_deps],
            override_options: _opts,
        )
        test(_exe.name(), _exe, env: _env)

        _sve_args = ['-fno-inline', '-march=armv8-a+sve']
        if cc.has_multi_arguments(_sve_args)
            _exe = executable(
                'Garm64-test-sve-signal',
                'Garm64-test-sve-signal.c',
                c_args: _sve_args,
                link_with: [libunwind_generic_lib, libunwind_lib],
                include_directories: _inc,
                dependencies: [libc_deps],
                override_options: _opts,
            )
            test(_exe.name(), _exe, env: _env)

            _exe = executable(
                'Larm64-test-sve-signal',
                'Larm64-test-sve-signal.c',
                c_args: _sve_args,
                link_with: libunwind_lib,
                include_directories: _inc,
                dependencies: [libc_deps],
                override_options: _opts,
            )
            test(_exe.name(), _exe, env: _env)
        endif

        _exe = executable(
            'aarch64-test-lr-fallback',
            'aarch64-test-lr-fallback.c',
            'aarch64-test-lr-fallback-asm.S',
            c_args: ['-DUNW_LOCAL_ONLY'],
            link_with: libunwind_lib,
            include_directories: _inc,
            dependencies: [libc_deps, threads_dep],
            override_options: _opts,
        )
        test(_exe.name(), _exe, env: _env)

        _exe = executable(
            'aarch64-test-vg-fallback',
            'aarch64-test-vg-fallback.c',
            c_args: ['-DUNW_LOCAL_ONLY'],
            link_with: libunwind_lib,
            include_directories: _inc,
            dependencies: [libc_deps],
            override_options: _opts,
        )
        test(_exe.name(), _exe, env: _env)

        _exe = executable(
            'Laarch64-test-signal-frame',
            'aarch64-test-signal-frame.c',
            c_args: ['-DUNW_LOCAL_ONLY'],
            link_with: libunwind_internal_local_lib,
            link_args: ['-Wl,--allow-multiple-definition'],
            include_directories: _inc,
            dependencies: [libc_deps],
            override_options: _opts,
        )
        test(_exe.name(), _exe, env: _env)

        _exe = executable(
            'Gaarch64-test-signal-frame',
            'aarch64-test-signal-frame.c',
            link_with: [libunwind_internal_lib, libunwind_internal_local_lib],
            link_args: ['-Wl,--allow-multiple-definition'],
            include_directories: _inc,
            dependencies: [libc_deps],
            override_options: _opts,
        )
        test(_exe.name(), _exe, env: _env)
    elif target_machine.cpu_family() in ['mips', 'mips64']
        _exe = executable(
            'Lmips-test-resume',
            'mips-test-resume.c',
            c_args: ['-DUNW_LOCAL_ONLY'],
            link_with: libunwind_lib,
            include_directories: _inc,
            dependencies: [libc_deps],
            override_options: _opts,
        )
        test(_exe.name(), _exe, env: _env)

        _exe = executable(
            'Gmips-test-resume',
            'mips-test-resume.c',
            link_with: [libunwind_generic_lib, libunwind_lib],
            include_directories: _inc,
            dependencies: [libc_deps],
            override_options: _opts,
        )
        test(_exe.name(), _exe, env: _env)

        _exe = executable(
            'mips-test-signal-frame',
            'mips-test-signal-frame.c',
            c_args: ['-DUNW_LOCAL_ONLY'],
            link_with: libunwind_lib,
            include_directories: _inc,
            dependencies: [libc_deps],
            override_options: _opts,
        )
        test(_exe.name(), _exe, env: _env)

        _exe = executable(
            'mips-test-mips16',
            'mips-test-mips16.c',
            'mips-test-mips16-asm.S',
            c_args: ['-DUNW_LOCAL_ONLY'],
            link_with: libunwind_lib,
            include_directories: _inc,
            dependencies: [libc_deps],
            override_options: _opts,
        )
        test(_exe.name(), _exe, env: _env)
    elif target_machine.cpu_family() == 'arm'
        _exe = executable(
            'Garm-test-debug-frame-bt',
            'Garm-test-debug-frame-bt.c',
            'ident.c',
            link_with: [libunwind_generic_lib, libunwind_lib],
            include_directories: _inc,
            dependencies: [libc_deps],
            override_options: _opts,
        )
        test(_exe.name(), _exe, env: _env)

        _exe = executable(
            'Larm-test-debug-frame-bt',
            'Larm-test-debug-frame-bt.c',
            'ident.c',
            link_with: libunwind_lib,
            include_directories: _inc,
            dependencies: [libc_deps],
            override_options: _opts,
        )
        test(_exe.name(), _exe, env: _env)
    endif

    if enable_unw_resume_tests
        _exe = executable(
            'Gtest-exc',
            'Gtest-exc.c',
            link_with: [libunwind_generic_lib, libunwind_lib],
            include_directories: _inc,
            dependencies: [libc_deps],
            override_options: _opts,
        )
        test(
            _exe.name(),
            _exe,
            env: _env,
        )

        _exe = executable(
            'Ltest-exc',
            'Ltest-exc.c',
            link_with: libunwind_lib,
            include_directories: _inc,
            dependencies: [libc_deps],
            override_options: _opts,
        )
        test(
            _exe.name(),
            _exe,
            env: _env,
        )

        _exe = executable(
            'Gtest-resume-sig',
            'Gtest-resume-sig.c',
            link_with: [libunwind_generic_lib, libunwind_lib],
            include_directories: _inc,
            dependencies: [libc_deps],
            override_options: _opts,
        )
        test(_exe.name(), _exe, env: _env)

        _exe = executable(
            'Ltest-resume-sig',
            'Ltest-resume-sig.c',
            link_with: libunwind_lib,
            include_directories: _inc,
            dependencies: [libc_deps],
            override_options: _opts,
        )
        test(_exe.name(), _exe, env: _env)

        _exe = executable(
            'Gtest-resume-sig-rt',
            'Gtest-resume-sig-rt.c',
            link_with: [libunwind_generic_lib, libunwind_lib],
            include_directories: _inc,
            dependencies: [libc_deps],
            override_options: _opts,
        )
        test(_exe.name(), _exe, env: _env)

        _exe = executable(
            'Ltest-resume-sig-rt',
            'Ltest-resume-sig-rt.c',
            link_with: libunwind_lib,
            include_directories: _inc,
            dependencies: [libc_deps],
            override_options: _opts,
        )
        test(_exe.name(), _exe, env: _env)
    endif

    if build_ptrace
        _tracee = executable(
            'ptrace-tracee',
            'ptrace-tracee.c',
            include_directories: _inc,
            dependencies: libc_deps,
            override_options: _opts,
        )

        test(
            _test_ptrace.name(),
            _test_ptrace,
            args: [_tracee],
            env: _env,
        )

        # These tests are only valid if PTRACE_SINGLESTEP works
        _should_fail = target_machine.cpu_family() in [
            'mips',
            'mips64',
            'or1k',
            'riscv',
            'arm',
            'loongarch64',
            'sparc64',
        ]

        _exe = executable(
            'mapper',
            'mapper.c',
            include_directories: _inc,
            dependencies: libc_deps,
            override_options: _opts,
        )
        _exe2 = executable(
            'test-ptrace-misc',
            'test-ptrace-misc.c',
            'ident.c',
            include_directories: _inc,
            dependencies: libc_deps,
            override_options: _opts,
        )

        # These drive test-ptrace directly, so they are only useful when
        # programs built for the host can be run here.
        if meson.can_run_host_binaries()
            test(
                'run-ptrace-mapper',
                _test_ptrace,
                args: ['-c', '-n', '-t', _exe],
                env: _env,
                should_fail: _should_fail,
            )

            test(
                'run-ptrace-misc',
                _test_ptrace,
                args: ['-c', '-t', _exe2],
                env: _env,
                should_fail: _should_fail,
            )
        endif
    endif

    if build_setjmp
        _exe = executable(
            'test-setjmp',
            'test-setjmp.c',
            link_with: libunwind_setjmp_lib,
            include_directories: _inc,
            dependencies: [libc_deps],
            override_options: _opts,
        )
        test(_exe.name(), _exe, env: _env)
    endif

    # Doesn't need support_cxx_exceptions (libunwind's own _Unwind_* API):
    # this just throws/catches via the toolchain's libgcc and checks that
    # libunwind's DWARF unwinder can walk the frames.
    _exe = executable(
        'Ltest-cxx-exceptions',
        'Ltest-cxx-exceptions.cxx',
        link_with: libunwind_lib,
        include_directories: _inc,
        dependencies: [libc_deps],
        override_options: _opts,
    )
    test(
        _exe.name(),
        _exe,
        env: _env,
    )

    if target_machine.system() == 'linux' and build_coredump
        _crasher = executable(
            'crasher',
            'crasher.c',
            include_directories: _inc,
            dependencies: libc_deps,
            override_options: _opts,
        )
        _exe = executable(
            'test-coredump-unwind',
            'test-coredump-unwind.c',
            link_with: [libunwind_coredump_lib, libunwind_generic_lib],
            include_directories: _inc,
            dependencies: libc_deps,
            override_options: _opts,
        )
        test(
            'run-coredump-unwind',
            sh,
            args: [files('run-coredump-unwind'), _crasher, _exe],
            depends: [_crasher, _exe],
            workdir: meson.current_build_dir(),
        )
        if lzma_dep.found()
            test(
                'run-coredump-unwind-mdi',
                sh,
                args: [files('run-coredump-unwind-mdi'), _crasher, _exe],
                depends: [_crasher, _exe],
                workdir: meson.current_build_dir(),
            )
        endif
        if target_machine.cpu_family() == 'x86_64' and cfg.has('CONFIG_DEBUG_FRAME')
            # CFI only in .debug_frame, and a realigned frame with DWARF
            # expressions.
            _crasher_df = executable(
                'crasher-debug-frame',
                'crasher.c',
                c_args: [
                    '-g',
                    '-fno-exceptions',
                    '-fno-asynchronous-unwind-tables',
                    '-fno-unwind-tables',
                    '-DCRASHER_REALIGN',
                ],
                include_directories: _inc,
                dependencies: libc_deps,
                override_options: _opts,
            )
            test(
                'run-coredump-unwind-debug-frame',
                sh,
                args: [files('run-coredump-unwind-debug-frame'), _crasher_df, _exe],
                depends: [_crasher_df, _exe],
                workdir: meson.current_build_dir(),
            )
        endif
    endif
endif
