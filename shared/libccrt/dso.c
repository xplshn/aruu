/* dso.c: what names the object a destructor of c++ belongs to. a start file of another compiler has it, and a c program
 * linked with a library written in c++ needs it */
__attribute__((visibility("hidden"))) void *__dso_handle = &__dso_handle;
