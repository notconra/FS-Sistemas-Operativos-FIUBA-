# fisop-fs


### Estructuras en memoria

El sistema de archivos implementado funciona de manera completamente residente en memoria RAM durante toda su ejecucion. La estructura central del diseno se basa en un conjunto de nodos enlazados que representan tanto archivos como directorios. Cada nodo contiene toda la informacion necesaria para operar sobre el contenido del filesystem, incluyendo metadatos, permisos, tamanio y relaciones jerarquicas. El objetivo principal de este enfoque es lograr una implementacion clara y simple, manteniendo a la vez la capacidad de representar una jerarquia de directorios similar al comportamiento de un sistema de archivos tradicional.

La estructura principal utilizada en memoria es el tipo node_t definido en los archivos fs.c y fs.h. Este nodo almacena el nombre del elemento, su tipo (archivo o directorio), permisos, tamanio, marcas de tiempo y punteros a su contenido o a sus hijos segun corresponda. Un archivo almacena sus datos directamente en un buffer en memoria, mientras que un directorio contiene un arreglo dinamico de punteros hacia otros nodos. Toda la jerarquia del filesystem parte de un nodo raiz creado durante la inicializacion en fs_init, que representa el directorio " / " y es el punto de partida para todas las operaciones.


![diagrama arbol](./img/diagrama_arbol.jpg){ width=500px }


### Mecanismo para encontrar un archivo a partir de un path

Para acceder a archivos o directorios a partir de un path, el sistema utiliza un proceso iterativo definido en fs_find_node. El path recibido se divide secuencialmente en sus componentes y se recorre la estructura de directorios avanzando desde la raiz. En cada paso se busca el siguiente componente utilizando la funcion interna find_in_dir, que examina los hijos del nodo actual en busca de un nombre coincidente. Si alguno de los componentes no existe, la operacion aborta devolviendo ENOENT. Este esquema reproduce el comportamiento de navegacion de un sistema de archivos real y garantiza que cualquier operacion posterior, como lectura, escritura, borrado o creacion, se aplique sobre el nodo correcto.


### Estructuras auxiliares utilizadas

El sistema utiliza diversas estructuras auxiliares para facilitar las operaciones. Las funciones node_new y node_free permiten crear y destruir nodos de manera controlada. Los directorios mantienen un arreglo dinamico de hijos, y la funcion interna encargada de agregarlos realiza la expansion del arreglo en caso de ser necesario. Los archivos almacenan su contenido en memoria mediante un buffer asignado dinamicamente que crece a demanda cuando se realizan escrituras. El manejo de errores se realiza utilizando los codigos estandar de errno, como ENOENT, ENOSPC, EEXIST o EISDIR, lo que permite integrarse sin inconvenientes con el entorno FUSE.


### Formato de serializacion del sistema de archivos en disco

Otro aspecto fundamental del diseno es la posibilidad de serializar y deserializar todo el sistema de archivos en un archivo externo para preservar su estado entre ejecuciones. Para esto se implementan las funciones fs_save y fs_load, junto con los procedimientos serialize_node y deserialize_node. El formato de serializacion consiste en recorrer recursivamente todo el arbol de nodos y escribir para cada uno su tipo, nombre, permisos, tamanio, marcas de tiempo, informacion del padre y contenido si se trata de un archivo. La reconstruccion invierte este proceso y permite restaurar exactamente la misma jerarquia mediante la lectura secuencial de estos datos. Este formato mantiene un orden estable y permite que el sistema recupere la misma estructura en una ejecucion posterior.

Las decisiones tomadas buscan mantener un equilibrio entre simplicidad y funcionalidad. La estructura en forma de arbol con arreglos dinamicos permite soportar jerarquias de directorios de cualquier profundidad sin necesidad de manejar estructuras mas complejas como inodos o tablas globales. El recorrido secuencial de paths y el manejo directo de memoria garantizan un funcionamiento eficiente y facil de razonar. Finalmente, el formato de serializacion lineal facilita la persistencia del sistema sin introducir dependencias externas ni estructuras dificiles de procesar.

En conjunto, el diseno implementado proporciona un sistema de archivos coherente, extendible y completamente funcional dentro del contexto del trabajo practico. Permite crear, leer, escribir y eliminar archivos y directorios, recorrer su contenido, y guardar y restaurar su estado en disco.