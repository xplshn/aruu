# what msg_test.c looks up
t_hello
    en-us          hello
    es-ar-sgo      hola
t_quoted
    en-us          a "name" \ with marks?
    es-ar-sgo      ¿un "nombre" \ con signos?
t_denied(program, right)
    en-us          {program} was not given the {right} right
    es-ar-sgo      no se ha dado el permiso {right} a {program}
t_copied(n)
    en-us.one      {n} file copied
    en-us          {n} files copied
    es-ar-sgo.one  se ha copiado {n} archivo
    es-ar-sgo      se han copiado {n} archivos
t_moved(n, folder)
    en-us.one      moved to {folder}
    en-us          {n} moved to {folder}
    es-ar-sgo.one  se ha movido a {folder}
    es-ar-sgo      se han movido {n} a {folder}
