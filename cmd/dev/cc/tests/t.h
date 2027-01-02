/* a test returns from main with the line of the check that failed */
#define CHECK(x)                                                                                   \
  do {                                                                                             \
    if (!(x))                                                                                      \
      return __LINE__ & 255;                                                                       \
  } while (0)
