Name:           devclean
Version:        1.2.0
Release:        1%{?dist}
Summary:        Developer cache inspection and cleanup utility
License:        MIT
URL:            https://github.com/ChinmayBansal010/devclean

%description
DevClean discovers common developer caches, reports their size and activity,
and provides guarded cleanup workflows.

%files
%{_bindir}/devclean
%{_mandir}/man1/devclean.1*

%changelog
* Fri Dec 11 2026 DevClean contributors <devclean@example.com> - 1.2.0-1
- Phase 7 cross-platform release packaging
