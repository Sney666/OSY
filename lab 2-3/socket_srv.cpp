// ***************************************************************************
//
// Program example for labs in subject Operating Systems
//
// Petr Olivka, Dept. of Computer Science, petr.olivka@vsb.cz, 2026
//
// Example of socket server.
//
// This program is example of socket server and it allows to connect and serve
// the only one client.
// The mandatory argument of program is port number for listening.
//
// ***************************************************************************

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdarg>
#include <cerrno>
#include <unistd.h>
#include <poll.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <semaphore.h>
#include <sys/mman.h>
#include <pthread.h>

#define N 3

#define STR_CLOSE   "close"
#define STR_QUIT    "quit"

// ***************************************************************************
// log messages

#define LOG_ERROR               0       // errors
#define LOG_INFO                1       // information and notifications
#define LOG_DEBUG               2       // debug messages

// debug flag
int g_debug = LOG_INFO;

void log_msg( int t_log_level, const char *t_form, ... )
{
    const char *out_fmt[] = {
            "ERR: (%d-%s) %s\n",
            "INF: %s\n",
            "DEB: %s\n" };

    if ( t_log_level && t_log_level > g_debug )
    {
        return;
    }

    char l_buf[ 4096 ];
    va_list l_arg;
    va_start( l_arg, t_form );

    vsnprintf( l_buf, sizeof( l_buf ), t_form, l_arg );

    va_end( l_arg );

    switch ( t_log_level )
    {
        case LOG_INFO:
        case LOG_DEBUG:
            fprintf( stdout, out_fmt[ t_log_level ], l_buf );
            break;

        case LOG_ERROR:
            fprintf( stderr, out_fmt[ t_log_level ], errno, strerror( errno ), l_buf );
            break;
    }
}

// ***************************************************************************
// help

const char g_help[] =
    "\n"
    "  Socket server example.\n"
    "\n"
    "  Use: %s [-h] [-d] port_number\n"
    "\n"
    "    -d  debug mode \n"
    "    -h  this help\n"
    "\n"
    ;

// ***************************************************************************

struct Queue {
    char items[10][256];
    int in = 0;
    int out = 0;
    sem_t empty;
    sem_t full;
    sem_t mutex;
};

Queue urgent_q;
Queue normal_q;

void* client_handler(void* arg) {
    int client_sock = *(int*)arg;
    free(arg);

    char buf[512] = "Task?\n";
    write(client_sock, buf, strlen(buf));
    // TODO: Zde pošleš klientovi "Task?\n" a přečteš si jeho odpověď.
    // Podle odpovědi ("producer\n" nebo "consumer\n") pak spustíš příslušnou logiku.
    int len = read(client_sock, buf, sizeof(buf) - 1);
    if(len <= 0){
        return nullptr;
    }
    buf[len] = '\0';

   if (strncmp(buf, "producer", 8) == 0) {
        while(1){
            int len = read(client_sock, buf, sizeof(buf) - 1);
            if (len <= 0)
                break;
            buf[len] = '\0';

            if(strncmp(buf, "URGENT:", 7) == 0){
                sem_wait(&urgent_q.empty);
                sem_wait(&urgent_q.mutex);

                strcpy(urgent_q.items[urgent_q.in], buf);
                urgent_q.in = (urgent_q.in + 1) % 10;

                sem_post(&urgent_q.mutex);
                sem_post(&urgent_q.full);

                write(client_sock, "OK\n", 3);
            }
            else if(strncmp(buf, "NORMAL:", 7) == 0){
                sem_wait(&normal_q.empty);
                sem_wait(&normal_q.mutex);

                strcpy(normal_q.items[normal_q.in], buf);
                normal_q.in = (normal_q.in + 1) % 10;

                sem_post(&normal_q.mutex);
                sem_post(&normal_q.full);

                write(client_sock, "OK\n", 3);
            }
        }
    }
    else if (strncmp(buf, "consumer", 8) == 0) {
        while(1) {
            bool message_sent = false;

            if (sem_trywait(&urgent_q.full) == 0) {
                sem_wait(&urgent_q.mutex);
                write(client_sock, urgent_q.items[urgent_q.out], strlen(urgent_q.items[urgent_q.out]));
                urgent_q.out = (urgent_q.out + 1) % 10;
                sem_post(&urgent_q.mutex);
                sem_post(&urgent_q.empty);
                
                message_sent = true;
            }
            else if (sem_trywait(&normal_q.full) == 0) {
                sem_wait(&normal_q.mutex);
                write(client_sock, normal_q.items[normal_q.out], strlen(normal_q.items[normal_q.out]));
                normal_q.out = (normal_q.out + 1) % 10;
                sem_post(&normal_q.mutex);
                sem_post(&normal_q.empty);
                
                message_sent = true;
            }
            else {
                usleep(10000);
                continue;
            }

            if (message_sent) {
                while(1) {
                    len = read(client_sock, buf, sizeof(buf) - 1);
                    
                    if (len <= 0) return nullptr; 
                    buf[len] = '\0';
                    if (strncmp(buf, "OK", 2) == 0) break;
                }
            }
        }
    }

    close(client_sock);
    return nullptr;
}

int main( int t_argc, char **t_argv )
{
    sem_init(&urgent_q.empty, 0, 10);
    sem_init(&urgent_q.full, 0, 0);
    sem_init(&urgent_q.mutex, 0, 1);

    sem_init(&normal_q.empty, 0, 10);
    sem_init(&normal_q.full, 0, 0);
    sem_init(&normal_q.mutex, 0, 1);

    int l_port = 0;

    // parsing arguments
    for ( int inx = 1; inx < t_argc; inx++ )
    {
        if ( strcmp( t_argv[ inx ], "-d" ) == 0 )
        {
            g_debug = LOG_DEBUG;
        }

        if ( strcmp( t_argv[ inx ], "-h" ) == 0 )
        {
            printf( g_help, t_argv[ 0 ] );
            exit( EXIT_SUCCESS );
        }

        if ( *t_argv[ inx ] != '-' )
        {
            if ( l_port == 0 )
            {
                l_port = atoi( t_argv[ inx ] );
            }
        }
    }

    if ( l_port <= 0 )
    {
        log_msg( LOG_INFO, "Bad or missing port number %d!", l_port );
        printf( g_help, t_argv[ 0 ] );
        exit( EXIT_FAILURE );
    }

    log_msg( LOG_INFO, "Server will listen on port: %d.", l_port );

    // socket creation
    int l_sock_listen = socket( AF_INET, SOCK_STREAM, 0 );
    if ( l_sock_listen < 0 )
    {
        log_msg( LOG_ERROR, "Unable to create socket.");
        exit( EXIT_FAILURE );
    }

    in_addr l_addr_any = { INADDR_ANY };
    sockaddr_in l_srv_addr;
    l_srv_addr.sin_family = AF_INET;
    l_srv_addr.sin_port = htons( l_port );
    l_srv_addr.sin_addr = l_addr_any;

    // Enable the port number reusing
    int l_opt = 1;
    if ( setsockopt( l_sock_listen, SOL_SOCKET, SO_REUSEADDR, &l_opt, sizeof( l_opt ) ) < 0 )
    {
      log_msg( LOG_ERROR, "Unable to set socket option!" );
    }

    // assign port number to socket
    if ( bind( l_sock_listen, (const sockaddr * ) &l_srv_addr, sizeof( l_srv_addr ) ) < 0 )
    {
        log_msg( LOG_ERROR, "Bind failed!" );
        close( l_sock_listen );
        exit( EXIT_FAILURE );
    }

    // listenig on set port
    if ( listen( l_sock_listen, 1 ) < 0 )
    {
        log_msg( LOG_ERROR, "Unable to listen on given port!" );
        close( l_sock_listen );
        exit( EXIT_FAILURE );
    }

    log_msg( LOG_INFO, "Enter 'quit' to quit server." );

    // go! Two loops inside.
    while ( 1 )
    {
        int l_sock_client = -1;

        // list of fd sources
        pollfd l_read_poll[ 2 ];

        l_read_poll[ 0 ].fd = STDIN_FILENO;
        l_read_poll[ 0 ].events = POLLIN;
        l_read_poll[ 1 ].fd = l_sock_listen;
        l_read_poll[ 1 ].events = POLLIN;

        while ( 1 ) // wait for new client
        {
            // select from fds
            int l_poll = poll( l_read_poll, 2, -1 );

            if ( l_poll < 0 )
            {
                log_msg( LOG_ERROR, "Function poll failed!" );
                exit( EXIT_FAILURE );
            }

            if ( l_read_poll[ 0 ].revents & POLLIN )
            { // data on stdin
                char buf[ 128 ];
                
                int l_len = read( STDIN_FILENO, buf, sizeof( buf) );
                if ( l_len == 0 )
                {
                    log_msg( LOG_DEBUG, "Stdin closed." );
                    exit( EXIT_SUCCESS );
                }
                if ( l_len < 0 )
                {
                    log_msg( LOG_DEBUG, "Unable to read from stdin!" );
                    exit( EXIT_FAILURE );
                }

                log_msg( LOG_DEBUG, "Read %d bytes from stdin", l_len );
                // request to quit?
                if ( !strncmp( buf, STR_QUIT, strlen( STR_QUIT ) ) )
                {
                    log_msg( LOG_INFO, "Request to 'quit' entered.");
                    close( l_sock_listen );
                    exit( EXIT_SUCCESS );
                }
            }

            if ( l_read_poll[ 1 ].revents & POLLIN )
            { // new client?
                sockaddr_in l_rsa;
                int l_rsa_size = sizeof( l_rsa );
                // new connection
                l_sock_client = accept( l_sock_listen, ( sockaddr * ) &l_rsa, ( socklen_t * ) &l_rsa_size );

                if ( l_sock_client < 0 )
                {
                    log_msg( LOG_ERROR, "Unable to accept new client." );
                    close( l_sock_listen );
                    exit( EXIT_FAILURE );
                }
                uint l_lsa = sizeof( l_srv_addr );

                int *sock_ptr = (int*)malloc(sizeof(int));
                *sock_ptr = l_sock_client;

                pthread_t thread_id;

                if (pthread_create(&thread_id, nullptr, client_handler, sock_ptr) != 0) {
                    log_msg(LOG_ERROR, "Nepodarilo se vytvorit vlakno!");
                    free(sock_ptr);
                    close(l_sock_client);
                }

                // my IP
                getsockname( l_sock_client, ( sockaddr * ) &l_srv_addr, &l_lsa );
                log_msg( LOG_INFO, "My IP: '%s'  port: %d",
                                 inet_ntoa( l_srv_addr.sin_addr ), ntohs( l_srv_addr.sin_port ) );
                // client IP
                getpeername( l_sock_client, ( sockaddr * ) &l_srv_addr, &l_lsa );
                log_msg( LOG_INFO, "Client IP: '%s'  port: %d",
                                 inet_ntoa( l_srv_addr.sin_addr ), ntohs( l_srv_addr.sin_port ) );

                break;
            }

        } // while wait for client
    } // while ( 1 )

    return 0;
} // main

