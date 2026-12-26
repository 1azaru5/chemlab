/* Put before every source file of a portable build. The compiler would take the newest version of
   hypot, from glibc 2.35. The older one computes the same and exists in every glibc. */
#if defined(__linux__) && defined(__x86_64__)
__asm__(".symver hypot,hypot@GLIBC_2.2.5");
#endif
