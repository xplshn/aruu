/* a raw deflate (rfc 1951) decoder */

#ifndef ARUU_INFLATE_H
#define ARUU_INFLATE_H

/* decodes source into dest, both lengths in and out. a null dest only counts.
 * 0 on success */
int inflate_raw(
    unsigned char       *dest,
    unsigned long       *destlen,
    const unsigned char *source,
    unsigned long       *sourcelen
);

#endif
