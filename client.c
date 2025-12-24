#include <stdio.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <string.h>

//FIFO сервера
#define SERVER_FIFO "/tmp/battleship_server"

int main() {
    //pid клиента, используем как уникальный идентификатор
    int pid = getpid();

    //создаем персональный FIFO для ответов сервера.
    char fifo[64];
    sprintf(fifo,"/tmp/client_%d_out",pid);
    mkfifo(fifo,0666);

    int srv = open(SERVER_FIFO,O_WRONLY); //открываем FIFO сервера на запись
    int in  = open(fifo,O_RDONLY|O_NONBLOCK); //открывем свой FIFO на чтение, NONBLOCK чтоб клиент не зависал

    char login[32];
    printf("Login: ");
    scanf("%s",login);

    printf("1) Create game\n2) Join game\n");
    int c;
    scanf("%d",&c);

    char msg[128];

    //отправка команд серверу
    if(c==1) {
        char name[32];
        printf("Game name: ");
        scanf("%s",name);
        sprintf(msg,"%d|%s|CREATE|%s\n",pid,login,name);
        write(srv,msg,strlen(msg));
    } else {
        char name[32];
        printf("Game name: ");
        scanf("%s",name);
        sprintf(msg,"%d|%s|JOIN|%s\n",pid,login,name);
        write(srv,msg,strlen(msg));
    }

    char buf[256];
    //основной цикл клиента. Он только читает сообщения сервера и отправляет ходы
    while(1) {
        int n = read(in,buf,sizeof(buf));
        if(n>0) {
            buf[n]=0;
            printf("%s",buf);

            //если сервер сообщает что сейчас ход игрока, то запрашиваем координаты
            if(strstr(buf,"Your turn")) {
                char mv[4];
                printf("Move (A0): ");
                scanf("%s",mv);
                sprintf(msg,"%d|%s|MOVE|%s\n",pid,login,mv);
                write(srv,msg,strlen(msg));
            }
        }
        usleep(100000);
    }
}
