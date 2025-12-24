#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <time.h>

#define SERVER_FIFO "/tmp/battleship_server" //путь к FIFO сервера, все клиенты пишут свои команды сюда
#define MAX_GAMES 2
#define FIELD 2

typedef struct {
    int pid; //pid клиента
    char login[32];
} Player;

typedef struct {
    char name[32];
    Player p1;
    Player p2;
    int has_p2; //флаг на то подключён ли второй игрок
    char f1[FIELD][FIELD];
    char f2[FIELD][FIELD];
    int turn;   //чей ход
    int active; //активна ли игра
} Game;

Game games[MAX_GAMES]; //массив всех игр на серве

// Отправка сообщений клиенту, для каждого создается свой персональный /tmp/client_<pid>_out
void send_to_client(int pid, const char *msg) {
    char fifo[64];
    sprintf(fifo, "/tmp/client_%d_out", pid);
    int fd = open(fifo, O_WRONLY);
    if(fd >= 0) {
        write(fd, msg, strlen(msg));
        close(fd);
    }
}

//инициализация поля, заполняем все клетки .
void init_field(char f[FIELD][FIELD]) {
    for(int i=0;i<FIELD;i++)
        for(int j=0;j<FIELD;j++)
            f[i][j]='.';
}

//размещение корабля случайным образом
void place_ship(char f[FIELD][FIELD], int size) {
    while(1) {
        int x = rand()%FIELD;
        int y = rand()%FIELD;
        int d = rand()%2; //направление, 0-гориз, 1-верт
        int ok = 1;
        
        //проверяем помещается ли вообще корабль
        for(int i=0;i<size;i++) {
            int nx = x + (d?i:0);
            int ny = y + (d?0:i);
            if(nx>=FIELD || ny>=FIELD || f[nx][ny]!='.')
                ok=0;
        }

        //если да то размещаем
        if(ok) {
            for(int i=0;i<size;i++) {
                int nx = x + (d?i:0);
                int ny = y + (d?0:i);
                f[nx][ny]='#';
            }
            return;
        }
    }
}

//настройка поля, в зависимости от размера поля выбирается набор кораблей чтоб сервер не зависал
void setup_field(char f[FIELD][FIELD]) {
    init_field(f);

    int ships[10];
    int count = 0;

    if(FIELD == 10) {
        int s[] = {4,3,3,2,2,2,1,1,1,1};
        memcpy(ships, s, sizeof(s));
        count = 10;
    } else if(FIELD >= 6) {
        int s[] = {3,2,2,1,1};
        memcpy(ships, s, sizeof(s));
        count = 5;
    } else {
        int s[] = {1,1};
        memcpy(ships, s, sizeof(s));
        count = 2;
    }

    for(int i=0;i<count;i++)
        place_ship(f, ships[i]);
}

//проверка остались ли #, если нет то все корабли уничтожены
int all_destroyed(char f[FIELD][FIELD]) {
    for(int i=0;i<FIELD;i++)
        for(int j=0;j<FIELD;j++)
            if(f[i][j]=='#') return 0;
    return 1;
}

//отправка поля клиенту, # скрываются и отправляются как . чтобы игрок не видел корабли противника
void send_field(int pid, char f[FIELD][FIELD]) {
    char buf[64];
    for(int i=0;i<FIELD;i++) {
        for(int j=0;j<FIELD;j++) {
            char c = f[i][j];
            if(c=='#') c='.';
            buf[j]=c;
        }
        buf[FIELD]='\n';
        buf[FIELD+1]=0;
        send_to_client(pid, buf);
    }
}

int valid_coord(int x, int y) {
    return x>=0 && x<10 && y>=0 && y<10;
}

int main() {
    srand(time(NULL));
    //создвем FIFO сервера
    unlink(SERVER_FIFO); //удаляем старый fifo если был
    mkfifo(SERVER_FIFO, 0666);

    int fd = open(SERVER_FIFO, O_RDONLY);
    char buf[256];

    printf("FIFO server started\n");
    
    //главный цикл, постоянно ждём комманды от клиента
    while(1) {
        int n = read(fd, buf, sizeof(buf)); //n=0 - все писатели закрылись
        if(n <= 0) continue;
        buf[n] = 0;

        int pid;
        char login[32], cmd[16], data[32];
        data[0]=0;

        //формат сообщения
        sscanf(buf,"%d|%31[^|]|%15[^|]|%31[^\n]",
               &pid, login, cmd, data);

        if(strcmp(cmd,"CREATE")==0) {
            for(int i=0;i<MAX_GAMES;i++) {
                if(!games[i].active) {
                    games[i].active=1;
                    strcpy(games[i].name,data);
                    games[i].p1.pid=pid;
                    strcpy(games[i].p1.login,login);
                    games[i].has_p2=0;
                    setup_field(games[i].f1);
                    send_to_client(pid,"Waiting for opponent...\n");
                    break;
                }
            }
        }

        else if(strcmp(cmd,"JOIN")==0) {
            for(int i=0;i<MAX_GAMES;i++) {
                Game *g=&games[i];
                if(g->active && !g->has_p2 &&
                   strcmp(g->name,data)==0) {

                    g->p2.pid=pid;
                    strcpy(g->p2.login,login);
                    setup_field(g->f2);
                    g->has_p2=1;
                    g->turn=1;

                    send_to_client(g->p1.pid,"Game started\n");
                    send_to_client(g->p2.pid,"Game started\n");

                    send_to_client(g->p1.pid,"Your turn\n");
                    send_field(g->p1.pid,g->f2);
                    break;
                }
            }
        }

        else if(strcmp(cmd,"MOVE")==0) {
            for(int i=0;i<MAX_GAMES;i++) {
                Game *g=&games[i];
                if(!g->active || !g->has_p2) continue;

                Player *cur = g->turn==1?&g->p1:&g->p2;
                Player *opp = g->turn==1?&g->p2:&g->p1;
                char (*oppf)[FIELD] = g->turn==1?g->f2:g->f1;

                if(cur->pid!=pid) continue;

                int x=data[0]-'A';
                int y=data[1]-'0';

                if(!valid_coord(x,y)) {
                    send_to_client(pid,"Invalid move\nYour turn\n");
                    send_field(pid,oppf);
                    break;
                }

                if(oppf[x][y]=='#') {
                    oppf[x][y]='x';
                    send_to_client(pid,"HIT\n");
                } else if(oppf[x][y]=='.') {
                    oppf[x][y]='o';
                    send_to_client(pid,"MISS\n");
                    g->turn = g->turn==1?2:1;
                } else {
                    send_to_client(pid,"Already shot\n");
                }

                send_field(pid,oppf);

                if(all_destroyed(oppf)) {
                    send_to_client(cur->pid,"YOU WIN\n");
                    send_to_client(opp->pid,"YOU LOSE\n");
                    g->active=0;
                    break;
                }

                if(g->turn!= (cur==&g->p1?1:2)) {
                    send_to_client(opp->pid,"Your turn\n");
                    send_field(opp->pid,
                               g->turn==1?g->f2:g->f1);
                } else {
                    send_to_client(cur->pid,"Your turn\n");
                }
                break;
            }
        }
    }
}
